#include "AnimalIconSubsystem.h"

#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "AnimalSubsystem.h"
#include "ColonyHudStyle.h"
#include "FrameCost.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"

namespace
{
	// Far under the map, apart from the item and building studios (InventoryPanelSubsystem, OrdersSubsystem).
	const FVector AnimIconStageAt(0.0, 0.0, -440000.0);
	// The young drawn smaller in the adult's frame (AnimalActor's stage scales: baby, young, grown).
	constexpr float AnimIconStageScale[3] = {0.5f, 0.75f, 1.0f};
	// How much wider than the skeleton the body is drawn (skin, fur, horns reach past the bones).
	constexpr double AnimIconBoneMargin = 1.28;

	TAutoConsoleVariable<float> GAnimalIconLight(
		TEXT("Animals.IconLight"), 0.06f, TEXT("Strength of the animal picture studio's lights (as Inventory.IconLight); read when the studio is made."), ECVF_Default);
	TAutoConsoleVariable<float> GAnimalIconExposure(
		TEXT("Animals.IconExposure"), 0.0f, TEXT("Exposure bias (stops) of the animal picture studio; read when the studio is made."), ECVF_Default);

	int32 AnimIconKey(colony::DefId Def, int32 Stage)
	{
		return static_cast<int32>(Def.value) * 4 + FMath::Clamp(Stage, 0, 2);
	}
}

bool UAnimalIconSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UAnimalIconSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAnimalIconSubsystem, STATGROUP_Tickables);
}

void UAnimalIconSubsystem::Deinitialize()
{
	Icons.Reset();
	Super::Deinitialize();
}

UTexture* UAnimalIconSubsystem::GetIcon(colony::DefId Def, int32 LifeStage)
{
	if (!Def.valid())
	{
		return nullptr;
	}
	const int32 Key = AnimIconKey(Def, LifeStage < 0 ? 2 : LifeStage);
	if (Ready.Contains(Key))
	{
		const TObjectPtr<UTextureRenderTarget2D>* Found = Icons.Find(Key);
		return Found ? Found->Get() : nullptr;
	}
	if (!NoModel.Contains(Key))
	{
		Wanted.AddUnique(Key);
	}
	return nullptr;
}

bool UAnimalIconSubsystem::EnsureStudio()
{
	if (Studio)
	{
		return true;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Studio = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(AnimIconStageAt), Params);
	if (!Studio)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Studio);
	Studio->SetRootComponent(Root);
	Root->RegisterComponent();
	Studio->SetActorLocation(AnimIconStageAt);
	Body = NewObject<USkeletalMeshComponent>(Studio);
	Body->SetupAttachment(Root);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCastShadow(false);
	Body->SetLightingChannels(false, false, true);  // the studio's lights alone, as the item studio
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Body->RegisterComponent();
	Camera = NewObject<USceneCaptureComponent2D>(Studio);
	Camera->SetupAttachment(Root);
	Camera->RegisterComponent();
	Camera->bCaptureEveryFrame = false;
	Camera->bCaptureOnMovement = false;
	Camera->ProjectionType = ECameraProjectionMode::Orthographic;
	Camera->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Camera->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Camera->ShowFlags.SetAtmosphere(false);
	Camera->ShowFlags.SetFog(false);
	Camera->ShowFlags.SetMotionBlur(false);
	Camera->ShowFlags.SetEyeAdaptation(false);
	Camera->ShowFlags.SetBloom(false);
	Camera->PostProcessBlendWeight = 1.0f;
	Camera->PostProcessSettings.bOverride_AutoExposureMethod = true;
	Camera->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	Camera->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Camera->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
	Camera->PostProcessSettings.bOverride_AutoExposureBias = true;
	Camera->PostProcessSettings.AutoExposureBias = GAnimalIconExposure.GetValueOnGameThread();
	return true;
}

bool UAnimalIconSubsystem::Pose(int32 Key)
{
	UWorld* World = GetWorld();
	USimAnimalSubsystem* Animals = World ? World->GetSubsystem<USimAnimalSubsystem>() : nullptr;
	const USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	if (!Animals || !Bridge || !Bridge->GetDefs())
	{
		return false;
	}
	colony::DefId Def;
	Def.value = static_cast<uint32>(Key / 4);
	const int32 Stage = Key % 4;
	if (Def.value >= Bridge->GetDefs()->size())
	{
		NoModel.Add(Key);
		return false;
	}
	const FString DefName = UTF8_TO_TCHAR(Bridge->GetDefs()->get(Def).defName().c_str());
	FSimAnimalArt Art;
	const FSimAnimalModel* Model = Animals->GetModelFor(FName(*DefName), Art);
	if (!Model || !Model->Mesh || !EnsureStudio())
	{
		NoModel.Add(Key);
		return false;
	}
	KeyNames.Add(Key, FString::Printf(TEXT("%s_%d"), *DefName, Stage));
	Body->SetSkeletalMesh(Model->Mesh);
	Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Body->SetRelativeRotation(FRotator(0.0, Model->YawOffset, 0.0));  // facing the studio's +X
	Body->SetRelativeScale3D(FVector(1.0));
	Body->SetRelativeLocation(FVector::ZeroVector);
	// Eyes, teeth and fur cards on the body's pose.
	for (int32 I = 0; I < Model->Parts.Num() || I < PartMeshes.Num(); ++I)
	{
		if (I >= Model->Parts.Num())
		{
			PartMeshes[I]->SetVisibility(false);
			continue;
		}
		if (I >= PartMeshes.Num())
		{
			USkeletalMeshComponent* Part = NewObject<USkeletalMeshComponent>(Studio);
			Part->SetupAttachment(Body);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetCastShadow(false);
			Part->SetLightingChannels(false, false, true);
			Part->RegisterComponent();
			PartMeshes.Add(Part);
		}
		PartMeshes[I]->SetSkeletalMesh(Model->Parts[I]);
		PartMeshes[I]->SetLeaderPoseComponent(Body);
		PartMeshes[I]->SetVisibility(true);
	}
	if (Model->Idle)
	{
		Body->SetAnimation(Model->Idle);
		Body->SetPosition(0.0f, false);
		Body->SetPlayRate(0.0f);
	}
	Body->TickAnimation(0.0f, false);
	Body->RefreshBoneTransforms();
	// Framed on the adult's skeleton in that pose: the bones' box, a little wider for the skin.
	FBox Bones(ForceInit);
	for (int32 B = 0; B < Body->GetNumBones(); ++B)
	{
		Bones += Body->GetBoneLocation(Body->GetBoneName(B), EBoneSpaces::WorldSpace);
	}
	if (!Bones.IsValid || Bones.GetExtent().GetMax() < 1.0)
	{
		Bones = Body->Bounds.GetBox();
	}
	const FVector Centre = Bones.GetCenter();
	const FVector Half = Bones.GetExtent() * AnimIconBoneMargin + FVector(4.0);
	// Side on, a little from the front and above, as an animal is told apart at a glance.
	const FVector Look = FVector(-0.35, -1.0, -0.38).GetSafeNormal();  // from the camera towards the animal
	const FRotator LookRot = Look.Rotation();
	const FVector Right = FRotationMatrix(LookRot).GetUnitAxis(EAxis::Y);
	const FVector Up = FRotationMatrix(LookRot).GetUnitAxis(EAxis::Z);
	double MinR = TNumericLimits<double>::Max(), MaxR = -MinR, MinU = MinR, MaxU = -MinR;
	for (int32 C = 0; C < 8; ++C)
	{
		const FVector P = Centre + FVector((C & 1) ? Half.X : -Half.X, (C & 2) ? Half.Y : -Half.Y, (C & 4) ? Half.Z : -Half.Z);
		const double R = FVector::DotProduct(P - Centre, Right);
		const double U = FVector::DotProduct(P - Centre, Up);
		MinR = FMath::Min(MinR, R);
		MaxR = FMath::Max(MaxR, R);
		MinU = FMath::Min(MinU, U);
		MaxU = FMath::Max(MaxU, U);
	}
	const double Width = FMath::Max(MaxR - MinR, MaxU - MinU);
	const FVector Aim = Centre + Right * ((MinR + MaxR) * 0.5) + Up * ((MinU + MaxU) * 0.5);
	Camera->OrthoWidth = static_cast<float>(Width);
	const double Back = Half.Size() * 3.0 + 200.0;
	Camera->SetWorldLocationAndRotation(Aim - Look * Back, LookRot);
	// A young one is drawn smaller, standing on the same ground in the same frame.
	const float StageScale = AnimIconStageScale[FMath::Clamp(Stage, 0, 2)];
	if (StageScale < 1.0f)
	{
		const FVector Feet(Aim.X, Aim.Y, Bones.Min.Z);
		const FVector Origin = Body->GetComponentLocation();
		Body->SetWorldScale3D(FVector(StageScale));
		Body->SetWorldLocation(Feet + (Origin - Feet) * StageScale);
	}
	// The studio's lights, placed and scaled for the animal's size so a mouse and an elephant are lit alike.
	TArray<UPointLightComponent*> Lights;
	Studio->GetComponents<UPointLightComponent>(Lights);
	const double Reach = FMath::Max(500.0, Half.Size() * 3.0);
	const float LightScale = FMath::Max(0.001f, GAnimalIconLight.GetValueOnGameThread()) * static_cast<float>(FMath::Square(Reach / 500.0));
	if (Lights.Num() < 2)
	{
		for (int32 I = Lights.Num(); I < 2; ++I)
		{
			UPointLightComponent* Light = NewObject<UPointLightComponent>(Studio);
			Light->SetupAttachment(Studio->GetRootComponent());
			Light->SetIntensityUnits(ELightUnits::Candelas);
			Light->SetCastShadows(false);
			Light->LightingChannels.bChannel0 = false;
			Light->LightingChannels.bChannel2 = true;
			Light->RegisterComponent();
			Lights.Add(Light);
		}
	}
	// A key from above, in front of the camera's side, and a softer fill from the other.
	Lights[0]->SetWorldLocation(Centre + (-Look * 0.7 + Right * 0.5 + FVector(0.0, 0.0, 0.8)).GetSafeNormal() * Reach);
	Lights[0]->SetIntensity(2400.0f * LightScale);
	Lights[0]->SetAttenuationRadius(static_cast<float>(Reach * 4.0));
	Lights[1]->SetWorldLocation(Centre + (-Look * 0.5 - Right * 0.8 + FVector(0.0, 0.0, 0.2)).GetSafeNormal() * Reach);
	Lights[1]->SetIntensity(900.0f * LightScale);
	Lights[1]->SetAttenuationRadius(static_cast<float>(Reach * 4.0));
	Camera->ShowOnlyComponents.Reset();
	Camera->ShowOnlyComponents.Add(Body);
	for (int32 I = 0; I < Model->Parts.Num() && I < PartMeshes.Num(); ++I)
	{
		Camera->ShowOnlyComponents.Add(PartMeshes[I]);
	}
	return true;
}

void UAnimalIconSubsystem::Capture()
{
	TObjectPtr<UTextureRenderTarget2D>& Target = Icons.FindOrAdd(Posing);
	if (!Target)
	{
		Target = NewObject<UTextureRenderTarget2D>(this);
		Target->RenderTargetFormat = RTF_RGBA8;
		const ImVec4 Back = ColonyHud::FieldBg();
		Target->ClearColor = FLinearColor(Back.x, Back.y, Back.z, 1.0f);
		Target->InitAutoFormat(IconPixels, IconPixels);
		Target->UpdateResourceImmediate(true);
	}
	Camera->TextureTarget = Target;
	Camera->CaptureScene();
	Ready.Add(Posing);
	++IconsMade;
}

void UAnimalIconSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("animal icon");
	if (Posing >= 0)
	{
		// The pose set last frame has been drawn into the skin by now: take the picture.
		if (++PoseFrames >= 2)
		{
			Capture();
			Posing = -1;
		}
		return;
	}
	while (!Wanted.IsEmpty())
	{
		const int32 Key = Wanted[0];
		Wanted.RemoveAt(0);
		if (Ready.Contains(Key) || NoModel.Contains(Key))
		{
			continue;
		}
		if (Pose(Key))
		{
			Posing = Key;
			PoseFrames = 0;
		}
		break;
	}
}

int32 UAnimalIconSubsystem::SaveIconsToDisk() const
{
	const FString Folder = FPaths::ProjectSavedDir() / TEXT("AnimalIcons");
	IFileManager::Get().MakeDirectory(*Folder, true);
	int32 Saved = 0;
	for (const TPair<int32, TObjectPtr<UTextureRenderTarget2D>>& Pair : Icons)
	{
		if (!Pair.Value || !Ready.Contains(Pair.Key))
		{
			continue;
		}
		FTextureRenderTargetResource* Resource = Pair.Value->GameThread_GetRenderTargetResource();
		TArray<FColor> Pixels;
		if (!Resource || !Resource->ReadPixels(Pixels) || Pixels.Num() != IconPixels * IconPixels)
		{
			continue;
		}
		for (FColor& Pixel : Pixels)
		{
			Pixel.A = 255;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(IconPixels, IconPixels, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
		const FString* Name = KeyNames.Find(Pair.Key);
		if (FFileHelper::SaveArrayToFile(Png, *(Folder / ((Name ? *Name : FString::FromInt(Pair.Key)) + TEXT(".png")))))
		{
			++Saved;
		}
	}
	return Saved;
}

void UAnimalIconSubsystem::DrawBadges(ImDrawList* Draw, const ImVec2& Min, float Size, int32 LifeStage, int32 Sex, const FString& AgeText)
{
	if (!Draw)
	{
		return;
	}
	// Sex, bottom right: the old signs drawn as lines (the HUD font has no glyphs for them), blue for a male, pink for a female.
	if (Sex == 0 || Sex == 1)
	{
		const float R = FMath::Max(2.5f, Size * 0.12f);
		const ImVec2 C(Min.x + Size - R * 1.6f, Min.y + Size - R * (Sex == 1 ? 2.1f : 1.5f));
		const ImU32 Col = Sex == 0 ? IM_COL32(110, 175, 255, 255) : IM_COL32(255, 135, 195, 255);
		const ImU32 Shadow = IM_COL32(0, 0, 0, 200);
		const float Line = FMath::Max(1.2f, Size * 0.045f);
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const ImU32 Ink = Pass == 0 ? Shadow : Col;
			const float W = Pass == 0 ? Line + 1.5f : Line;
			Draw->AddCircle(C, R, Ink, 16, W);
			if (Sex == 0)
			{
				// Mars: an arrow out to the top right.
				const ImVec2 From(C.x + R * 0.7071f, C.y - R * 0.7071f);
				const ImVec2 Tip(C.x + R * 1.6f, C.y - R * 1.6f);
				Draw->AddLine(From, Tip, Ink, W);
				Draw->AddLine(Tip, ImVec2(Tip.x - R * 0.7f, Tip.y), Ink, W);
				Draw->AddLine(Tip, ImVec2(Tip.x, Tip.y + R * 0.7f), Ink, W);
			}
			else
			{
				// Venus: a cross below.
				Draw->AddLine(ImVec2(C.x, C.y + R), ImVec2(C.x, C.y + R * 2.0f), Ink, W);
				Draw->AddLine(ImVec2(C.x - R * 0.55f, C.y + R * 1.5f), ImVec2(C.x + R * 0.55f, C.y + R * 1.5f), Ink, W);
			}
		}
	}
	// A young one's stage (or the age given), top left on a dark tag.
	FString Tag = AgeText;
	if (Tag.IsEmpty() && LifeStage >= 0 && LifeStage < 2)
	{
		Tag = LifeStage == 0 ? TEXT("baby") : TEXT("young");
	}
	if (!Tag.IsEmpty())
	{
		const FTCHARToUTF8 Utf8(*Tag);
		const float FontSize = FMath::Clamp(Size * 0.26f, 8.0f, ImGui::GetFontSize());
		const ImVec2 TextSize = ImGui::GetFont()->CalcTextSizeA(FontSize, FLT_MAX, 0.0f, Utf8.Get());
		const ImVec2 At(Min.x + 1.0f, Min.y + 1.0f);
		Draw->AddRectFilled(At, ImVec2(At.x + TextSize.x + 4.0f, At.y + TextSize.y + 1.0f), IM_COL32(8, 12, 10, 200), 2.0f);
		Draw->AddText(ImGui::GetFont(), FontSize, ImVec2(At.x + 2.0f, At.y), LifeStage == 0 ? IM_COL32(255, 220, 140, 255) : IM_COL32(200, 235, 170, 255), Utf8.Get());
	}
}

void UAnimalIconSubsystem::DrawIcon(UWorld* World, colony::DefId Def, int32 LifeStage, int32 Sex, float Size, const FString& AgeText)
{
	const ImVec2 At = ImGui::GetCursorScreenPos();
	ImGui::Dummy(ImVec2(Size, Size));
	ImDrawList* Draw = ImGui::GetWindowDrawList();
	const ImVec2 End(At.x + Size, At.y + Size);
	Draw->AddRectFilled(At, End, IM_COL32(14, 21, 18, 250), 2.0f);
	UAnimalIconSubsystem* Self = World ? World->GetSubsystem<UAnimalIconSubsystem>() : nullptr;
	if (UTexture* Picture = Self ? Self->GetIcon(Def, LifeStage) : nullptr)
	{
		Draw->AddImage(ImTextureRef(Picture), At, End);
	}
	DrawBadges(Draw, At, Size, LifeStage, Sex, AgeText);
}
