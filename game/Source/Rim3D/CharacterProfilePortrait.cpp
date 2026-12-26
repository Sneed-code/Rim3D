// The live picture of the main character on the profile screen (docs/design/character-profile.md "The picture").
//
// The character in the world is never photographed: it may be lying down, in the dark or behind a tree. As the title screen
// does, a second pawn actor with the same looks and clothes stands in a studio far under the map, breathing, lit by the
// studio's own lights (lighting channel 2, nothing else reaches it) at a fixed exposure. It exists only while the profile is
// open on a page that shows it.
#include "CharacterProfileSubsystem.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

#include "PawnActor.h"
#include "PawnAnimInstance.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "WornBeltSubsystem.h"

#include "ColonySim/Snapshot.h"

namespace
{
	// Far under the map, away from the item pictures' studio (-420000), the title's and the mugshots'.
	const FVector CpStudioAt(60000.0, 0.0, -400000.0);
	constexpr int32 CpPictureWide = 1024;
	constexpr int32 CpPictureHigh = 1152;
	constexpr float CpPictureFov = 26.0f;
	/** The body, hair and clothes are built and settle this long before the picture shows. */
	constexpr double CpSettleSeconds = 0.6;
	constexpr double CpGiveUpSeconds = 12.0;
	const TCHAR* const CpIdlePaths[] = {
		TEXT("/Game/Characters/UEFN_Mannequin/Animations/Idle/M_Neutral_Stand_Idle_Loop.M_Neutral_Stand_Idle_Loop"),
		TEXT("/Game/Rim3D/Generated/Animations/Mixamo/Longbow/A_ProLongbowUnarmedIdle01.A_ProLongbowUnarmedIdle01"),
	};

	TAutoConsoleVariable<float> GCpLight(
		TEXT("Profile.Light"), 1.0f, TEXT("Strength of the profile picture's studio lights (1 = key 60, fill 22, rim 45 candelas)."), ECVF_Default);
	TAutoConsoleVariable<float> GCpExposure(
		TEXT("Profile.Exposure"), 0.0f, TEXT("Exposure bias (stops) of the profile picture's fixed exposure."), ECVF_Default);
}

void UCharacterProfileSubsystem::EndPortrait()
{
	if (PortraitDouble)
	{
		PortraitDouble->Destroy();
	}
	PortraitDouble = nullptr;
	PortraitOf = 0;
	PortraitBody.Reset();
	bPortraitReady = false;
	bPortraitPosed = false;
}

bool UCharacterProfileSubsystem::EnsurePortraitStudio()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	if (!PortraitStudio)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		PortraitStudio = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(CpStudioAt), Params);
		if (!PortraitStudio)
		{
			return false;
		}
		USceneComponent* Root = NewObject<USceneComponent>(PortraitStudio, TEXT("ProfileRoot"));
		PortraitStudio->SetRootComponent(Root);
		Root->RegisterComponent();
		PortraitStudio->SetActorLocation(CpStudioAt);
		// The camera stands on +X and looks back; key from its right and above, fill from its left, a cool rim behind.
		const auto AddLight = [this, Root](const TCHAR* Name, const FVector& Offset, const FLinearColor& Colour)
		{
			UPointLightComponent* Light = NewObject<UPointLightComponent>(PortraitStudio, Name);
			Light->SetupAttachment(Root);
			Light->SetRelativeLocation(Offset);
			Light->SetIntensityUnits(ELightUnits::Candelas);
			Light->SetIntensity(1.0f);
			Light->SetLightColor(Colour);
			Light->SetAttenuationRadius(1200.0f);
			Light->SetSourceRadius(35.0f);
			Light->SetSoftSourceRadius(60.0f);
			Light->SetCastShadows(false);
			Light->LightingChannels.bChannel0 = false;
			Light->LightingChannels.bChannel2 = true;
			Light->RegisterComponent();
		};
		AddLight(TEXT("ProfileKey"), FVector(260.0, 170.0, 250.0), FLinearColor(1.0f, 0.95f, 0.88f));
		AddLight(TEXT("ProfileFill"), FVector(260.0, -220.0, 110.0), FLinearColor(0.80f, 0.92f, 1.0f));
		AddLight(TEXT("ProfileRim"), FVector(-220.0, -130.0, 230.0), FLinearColor(0.55f, 1.0f, 0.82f));

		PortraitCapture = NewObject<USceneCaptureComponent2D>(PortraitStudio, TEXT("ProfileCapture"));
		PortraitCapture->SetupAttachment(Root);
		PortraitCapture->RegisterComponent();
		PortraitCapture->bCaptureEveryFrame = false;
		PortraitCapture->bCaptureOnMovement = false;
		PortraitCapture->bAlwaysPersistRenderingState = true;
		PortraitCapture->FOVAngle = CpPictureFov;
		PortraitCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		PortraitCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		PortraitCapture->ShowFlags.SetAtmosphere(false);
		PortraitCapture->ShowFlags.SetFog(false);
		PortraitCapture->ShowFlags.SetVolumetricFog(false);
		PortraitCapture->ShowFlags.SetMotionBlur(false);
		PortraitCapture->ShowFlags.SetEyeAdaptation(false);
		PortraitCapture->ShowFlags.SetBloom(false);
		PortraitCapture->ShowFlags.SetSkyLighting(false);
		PortraitCapture->ShowFlags.SetAmbientOcclusion(false);
		PortraitCapture->ShowFlags.SetDynamicShadows(false);
		PortraitCapture->ShowFlags.SetLensFlares(false);
		PortraitCapture->ShowFlags.SetDepthOfField(false);
		// Its own fixed exposure and no Lumen: nothing but the studio's lights, noon or midnight.
		PortraitCapture->PostProcessBlendWeight = 1.0f;
		FPostProcessSettings& Post = PortraitCapture->PostProcessSettings;
		Post.bOverride_AutoExposureMethod = true;
		Post.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
		Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		Post.AutoExposureApplyPhysicalCameraExposure = false;
		Post.bOverride_AutoExposureBias = true;
		Post.bOverride_LocalExposureHighlightContrastScale = true;
		Post.LocalExposureHighlightContrastScale = 1.0f;
		Post.bOverride_LocalExposureShadowContrastScale = true;
		Post.LocalExposureShadowContrastScale = 1.0f;
		Post.bOverride_DynamicGlobalIlluminationMethod = true;
		Post.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
		Post.bOverride_ReflectionMethod = true;
		Post.ReflectionMethod = EReflectionMethod::None;
		Post.bOverride_VignetteIntensity = true;
		Post.VignetteIntensity = 0.0f;
	}
	if (!PortraitTarget)
	{
		PortraitTarget = NewObject<UTextureRenderTarget2D>(this);
		PortraitTarget->RenderTargetFormat = RTF_RGBA8;
		PortraitTarget->ClearColor = FLinearColor(0.0040f, 0.0085f, 0.0068f, 1.0f);  // the page's own dark, faded in at the edges
		PortraitTarget->InitAutoFormat(CpPictureWide, CpPictureHigh);
		PortraitTarget->UpdateResourceImmediate(true);
	}
	return PortraitCapture != nullptr;
}

void UCharacterProfileSubsystem::UpdatePortrait(USimSubsystem& Bridge, float DeltaTime)
{
	UWorld* World = GetWorld();
	USimPawnSubsystem* Pawns = World ? World->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const colony::Entity Pawn = GetCharacter();
	const ASimPawnActor* Source = Pawns && Pawns->AreAssetsLoaded() && Pawn != colony::kNoEntity ? Pawns->FindPawn(Pawn) : nullptr;
	if (!Source || !Source->HasLooks())
	{
		return;  // the last picture stays up; the character has no body in the world to copy yet
	}
	const uint32 Key = static_cast<uint32>(entt::to_integral(Pawn));
	if (PortraitDouble && (PortraitOf != Key || PortraitBody != Source->GetLooks().MakeHuman))
	{
		EndPortrait();
	}
	if (!EnsurePortraitStudio())
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	const float BodyYaw = PortraitYaw;
	if (!PortraitDouble)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		PortraitDouble = World->SpawnActor<ASimPawnActor>(CpStudioAt, FRotator(0.0, BodyYaw, 0.0), Params);
		if (!PortraitDouble)
		{
			return;
		}
		PortraitDouble->Setup(*Pawns, colony::kNoEntity, 400.0f, false);
		PortraitDouble->SetDetail(ESimPawnDetail::Full, 0.0f);
		PortraitDouble->ApplyLooks(*Pawns, Source->GetLooks());
		PortraitOf = Key;
		PortraitBody = Source->GetLooks().MakeHuman;
		PortraitStarted = Now;
		bPortraitPosed = false;
		bPortraitReady = false;
	}
	ASimPawnActor& Double = *PortraitDouble;
	Double.SetActorLocationAndRotation(CpStudioAt, FRotator(0.0, BodyYaw, 0.0));
	if (!Source->GetAppliedCreatorLook().IsEmpty())
	{
		Double.ApplyCreatorLook(Source->GetAppliedCreatorLook());
	}
	const bool bBody = Double.GetMakeHumanMesh() != nullptr || PortraitBody.IsEmpty();
	if (bBody && Source->HasApparel() && (!Double.HasApparel() || Double.GetApparelKey() != Source->GetApparelKey()))
	{
		Double.ApplyApparel(*Pawns, Source->GetApparel(), Source->GetApparelKey());
	}
	if (UWornBeltSubsystem* const Belts = World->GetSubsystem<UWornBeltSubsystem>())
	{
		Belts->ShowOn(Double, Belts->DrawnOn(*Source));
	}
	Double.SyncGarmentMorphs();
	Double.UpdateGarmentBends();
	// Drawn only into the studio's camera, never on screen: without this a body that poses only when rendered never would
	// (the mugshots' black pictures, 2026-12-11).
	{
		TInlineComponentArray<USkeletalMeshComponent*> Skinned(&Double);
		for (USkeletalMeshComponent* Skin : Skinned)
		{
			Skin->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
		if (PortraitBody.IsEmpty() && Double.GetBody() && !Double.GetBody()->IsVisible())
		{
			Double.GetBody()->SetVisibility(true, false);
		}
	}
	if (USimPawnAnimInstance* Anim = Double.GetAnim())
	{
		FSimPawnAnimInputs& In = Anim->Inputs;
		In.Location = CpStudioAt;
		In.Yaw = BodyYaw;
		In.Velocity = FVector::ZeroVector;
		In.CruiseSpeed = 400.0f;
		In.Detail = ESimPawnDetail::Full;
		In.bTeleported = !bPortraitPosed;
		In.bHoldFacing = false;
		In.bStandTwist = false;
		In.bTurnFeet = false;
		In.bLegsFromClip = false;
		In.bHitLayer = false;
		In.Route.Reset();
		if (!bPortraitPosed && bBody)
		{
			for (const TCHAR* Path : CpIdlePaths)
			{
				UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
				if (Clip && Clip->GetPlayLength() > 0.1f)
				{
					Anim->PlaySlotAnimationAsDynamicMontage(Clip, FAnimSlotGroup::DefaultSlotName, 0.0f, 0.2f, 1.0f, 100000);
					break;
				}
			}
			bPortraitPosed = true;
		}
	}
	// Lit by the studio's lights alone, and seen only by the studio's camera.
	TArray<AActor*> Shown;
	Double.GetAttachedActors(Shown, true, true);
	Shown.Add(&Double);
	PortraitCapture->ShowOnlyActors.Reset();
	for (AActor* Actor : Shown)
	{
		PortraitCapture->ShowOnlyActors.Add(Actor);
		TInlineComponentArray<UPrimitiveComponent*> Parts(Actor);
		for (UPrimitiveComponent* Part : Parts)
		{
			if (Part->LightingChannels.bChannel0 || !Part->LightingChannels.bChannel2)
			{
				Part->SetLightingChannels(false, false, true);
			}
			if (!Part->bVisibleInSceneCaptureOnly)
			{
				Part->SetVisibleInSceneCaptureOnly(true);
			}
		}
	}
	const double Age = Now - PortraitStarted;
	const bool bBuilt = bBody && (Double.HasApparel() || !Source->HasApparel()) &&
		(Source->GetAppliedCreatorLook().IsEmpty() || Double.GetAppliedCreatorLook() == Source->GetAppliedCreatorLook());
	if ((!bBuilt && Age < CpGiveUpSeconds) || Age < CpSettleSeconds)
	{
		return;
	}
	if (!bPortraitReady)
	{
		Double.PrestreamTextures(20.0f, true);
	}

	// The whole figure, head to toe, straight on at chest height.
	const float Tall = 185.0f * Double.GetBodyScale();
	const float VerticalHalf = FMath::DegreesToRadians(CpPictureFov * 0.5f);
	const float Aspect = static_cast<float>(CpPictureWide) / static_cast<float>(CpPictureHigh);
	// (the field of view is the width's; the height sees more by the picture's shape)
	const float Distance = 0.56f * Tall * Aspect / FMath::Tan(VerticalHalf);
	const FVector Middle = CpStudioAt + FVector(0.0, 0.0, Tall * 0.50f);
	const FVector Eye = Middle + FVector(Distance, 0.0, Tall * 0.06f);
	PortraitCapture->SetWorldLocationAndRotation(Eye, (Middle - Eye).Rotation());
	const float LightScale = FMath::Max(0.0f, GCpLight.GetValueOnGameThread());
	TInlineComponentArray<UPointLightComponent*> Lights(PortraitStudio);
	for (UPointLightComponent* Light : Lights)
	{
		const FString Name = Light->GetName();
		Light->SetIntensity(LightScale * (Name == TEXT("ProfileKey") ? 60.0f : Name == TEXT("ProfileFill") ? 22.0f : 45.0f));
	}
	PortraitCapture->PostProcessSettings.AutoExposureBias = GCpExposure.GetValueOnGameThread();
	PortraitCapture->TextureTarget = PortraitTarget;
	PortraitCapture->CaptureScene();
	bPortraitReady = true;
	++Stats.PortraitFrames;
}
