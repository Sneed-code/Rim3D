// Colonist mugshots for the colonist bar (docs/design/ui-layout.md "Colonists").
//
// sneed 2026-12-11, after many tries that photographed the living pawn ("they keep changing and on different angles ...
// no weird postures, no weird light, no black blanks"): a picture is never taken of the pawn in the world. A photo double
// is built instead: a second pawn actor with the colonist's looks, creator look and worn clothes, standing in one still
// idle pose in a studio far under the map, lit by the studio's own lights (lighting channel 2, nothing else reaches it)
// at a fixed exposure, and photographed straight in front of the face. It is taken again only when the colonist's looks
// or clothes change. A picture that comes out blank is never shown: it is taken into a scratch target first, checked,
// and only then into the colonist's own.
#include "ColonyHudSubsystem.h"

#include "AnimationRuntime.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/MeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TextureResource.h"

#include "OverseerSubsystem.h"
#include "PawnActor.h"
#include "PawnAnimInstance.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>

namespace
{
	// The picture: a close-up of the face, straight on at eye height, 512 square.
	constexpr int32 MugSize = 512;
	constexpr float MugFov = 20.0f;        // degrees
	constexpr float MugDistance = 85.0f;   // cm from the face: about 30 cm of head in the picture, chin to crown
	constexpr float MugLift = 2.0f;        // cm from the head bone up to the middle of the face (9 framed the forehead, PC 2026-11-26)
	// Where the double stands: far under the map, away from the item picture studio (-420000) and the build menu's.
	const FVector MugStudioAt(0.0, 60000.0, -380000.0);
	// The double's first seconds: its body, hair, clothes and their soft bones build and settle.
	constexpr double MugSettleSeconds = 2.0;
	// After its textures were asked to stream in full, before the picture.
	constexpr double MugStreamSeconds = 0.75;
	// Taken anyway once this old (a body that never finishes building), seconds.
	constexpr double MugGiveUpSeconds = 15.0;
	// The backdrop: a mid grey-green, so dark hair still reads against it (on near-black it vanished, PC 2026-11-26).
	const FLinearColor MugBackdrop(0.16f, 0.19f, 0.19f, 1.0f);
	// The still pose: the neutral standing idle's first frame (the title stage's second choice).
	const TCHAR* const MugIdlePaths[] = {
		TEXT("/Game/Characters/UEFN_Mannequin/Animations/Idle/M_Neutral_Stand_Idle_Loop.M_Neutral_Stand_Idle_Loop"),
		TEXT("/Game/Rim3D/Generated/Animations/Mixamo/Longbow/A_ProLongbowUnarmedIdle01.A_ProLongbowUnarmedIdle01"),
	};

	TAutoConsoleVariable<float> GMugLight(
		TEXT("Hud.MugshotLight"), 1.0f, TEXT("Strength of the mugshot studio's lights (1 = key 9, fill 4, rim 5 candelas); read at each picture."), ECVF_Default);
	TAutoConsoleVariable<float> GMugExposure(
		TEXT("Hud.MugshotExposure"), 0.0f, TEXT("Exposure bias (stops) of the mugshot studio's fixed exposure; read at each picture."), ECVF_Default);

	/** The things a look or apparel change touches, so a mugshot is taken again when they change (and only then). The look
	 *  is hashed by what it is: View.looks is only its place in this snapshot's list, which moves whenever anyone with a look
	 *  arrives, leaves or dies (sneed 2026-12-03: "the mugshots update - it should not do this"). */
	uint64 MugLookSignature(const colony::Snapshot& Snapshot, const colony::ThingView& View)
	{
		uint64 Hash = 1469598103934665603ull;
		const auto Mix = [&Hash](uint64 Value) { Hash = (Hash ^ Value) * 1099511628211ull; };
		const auto MixText = [&Mix](const std::string& Text)
		{
			for (const char C : Text)
			{
				Mix(static_cast<uint8>(C));
			}
			Mix(0xFFu);
		};
		if (View.looks >= 0 && static_cast<size_t>(View.looks) < Snapshot.looks.size())
		{
			const colony::PawnLooksView& Look = Snapshot.looks[static_cast<size_t>(View.looks)];
			MixText(Look.creator);
			MixText(Look.hairStyle);
			MixText(Look.beard);
			Mix(static_cast<uint64>(Look.female ? 1 : 2));
			Mix(static_cast<uint64>(FMath::RoundToInt(Look.hair.r * 255.0f)) | (static_cast<uint64>(FMath::RoundToInt(Look.hair.g * 255.0f)) << 8) |
				(static_cast<uint64>(FMath::RoundToInt(Look.hair.b * 255.0f)) << 16));
			Mix(static_cast<uint64>(Look.tattoos.size() * 64 + Look.scars.size()));
		}
		for (uint32 Index = 0; Index < View.apparelCount; ++Index)
		{
			const colony::ApparelView& Piece = Snapshot.apparel[View.firstApparel + Index];
			Mix(static_cast<uint64>(Piece.def.value + 1));
		}
		Mix(static_cast<uint64>(View.hideGear ? 7 : 3));
		return Hash;
	}

	uint64 MugTextHash(const FString& Text)
	{
		return static_cast<uint64>(GetTypeHash(Text)) * 0x9E3779B97F4A7C15ull + static_cast<uint64>(Text.Len());
	}

	/** The pawn actor is ready to be copied: its looks and clothes are on, and its MakeHuman body is built if it has one. */
	bool MugSourceReady(const ASimPawnActor& Actor)
	{
		if (!Actor.HasLooks() || !Actor.HasApparel())
		{
			return false;
		}
		return Actor.GetLooks().MakeHuman.IsEmpty() || Actor.GetMakeHumanMesh() != nullptr;
	}

	/** Share of the middle of the picture that is not the backdrop: a face fills most of it, a blank none. */
	float MugFilledShare(UTextureRenderTarget2D& Target)
	{
		FTextureRenderTargetResource* Resource = Target.GameThread_GetRenderTargetResource();
		TArray<FColor> Pixels;
		if (!Resource || !Resource->ReadPixels(Pixels) || Pixels.Num() != Target.SizeX * Target.SizeY)
		{
			return 0.0f;
		}
		const FColor Back = MugBackdrop.ToFColor(true);
		const int32 W = Target.SizeX;
		const int32 H = Target.SizeY;
		int32 Filled = 0;
		int32 Dark = 0;
		int32 Counted = 0;
		for (int32 Y = H / 4; Y < H * 3 / 4; Y += 4)
		{
			for (int32 X = W / 4; X < W * 3 / 4; X += 4)
			{
				const FColor& P = Pixels[Y * W + X];
				const int32 Diff = FMath::Abs(P.R - Back.R) + FMath::Abs(P.G - Back.G) + FMath::Abs(P.B - Back.B);
				Filled += Diff > 24 ? 1 : 0;
				Dark += (P.R + P.G + P.B) < 30 ? 1 : 0;
				++Counted;
			}
		}
		if (Counted == 0 || Dark * 2 > Counted)
		{
			return 0.0f;  // more than half black: the black blank sneed saw, never shown
		}
		return static_cast<float>(Filled) / static_cast<float>(Counted);
	}
}

UTexture* UColonyHudSubsystem::GetMugshot(colony::Entity Pawn) const
{
	const FMugshot* Found = Mugshots.Find(static_cast<uint32>(entt::to_integral(Pawn)));
	return Found && Found->Target ? Found->Target.Get() : nullptr;
}

int32 UColonyHudSubsystem::GetMugshotCount() const
{
	int32 Count = 0;
	for (const TPair<uint32, FMugshot>& Entry : Mugshots)
	{
		Count += Entry.Value.Target ? 1 : 0;
	}
	return Count;
}

UTexture* UColonyHudSubsystem::GetMugshotGrey(colony::Entity Pawn)
{
	FMugshot* Found = Mugshots.Find(static_cast<uint32>(entt::to_integral(Pawn)));
	if (!Found || !Found->Target)
	{
		return nullptr;
	}
	if (Found->Grey)
	{
		return Found->Grey.Get();
	}
	// Read the colour picture back once and keep a small grey copy (the bar draws it at about a fifth of its size, so 128
	// square, box-filtered, is as sharp as the picture and never sparkles).
	FTextureRenderTargetResource* Resource = Found->Target->GameThread_GetRenderTargetResource();
	TArray<FColor> Pixels;
	const int32 Size = Found->Target->SizeX;
	if (!Resource || Size <= 0 || Found->Target->SizeY != Size || !Resource->ReadPixels(Pixels) || Pixels.Num() != Size * Size)
	{
		return Found->Target.Get();
	}
	const int32 Out = FMath::Min(128, Size);
	const int32 Step = Size / Out;
	TArray<FColor> Small;
	Small.SetNumUninitialized(Out * Out);
	for (int32 Y = 0; Y < Out; ++Y)
	{
		for (int32 X = 0; X < Out; ++X)
		{
			float Sum = 0.0f;
			for (int32 DY = 0; DY < Step; ++DY)
			{
				for (int32 DX = 0; DX < Step; ++DX)
				{
					const FColor& P = Pixels[(Y * Step + DY) * Size + X * Step + DX];
					Sum += 0.299f * P.R + 0.587f * P.G + 0.114f * P.B;
				}
			}
			const uint8 Grey = static_cast<uint8>(FMath::Clamp(Sum / static_cast<float>(Step * Step), 0.0f, 255.0f));
			Small[Y * Out + X] = FColor(Grey, Grey, Grey, 255);
		}
	}
	UTexture2D* Texture = UTexture2D::CreateTransient(Out, Out, PF_B8G8R8A8);
	if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.IsEmpty())
	{
		return Found->Target.Get();
	}
	void* Data = Texture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Small.GetData(), Small.Num() * sizeof(FColor));
	Texture->GetPlatformData()->Mips[0].BulkData.Unlock();
	Texture->SRGB = true;
	Texture->UpdateResource();
	Found->Grey = Texture;
	MugshotGreys.Add(Texture);
	return Texture;
}

void UColonyHudSubsystem::ResetMugshots()
{
	EndMugshotJob();
	Mugshots.Reset();
	MugshotTargets.Reset();
	MugshotGreys.Reset();
	bMugshotsDue = false;
}

void UColonyHudSubsystem::RetakeMugshots()
{
	// The old pictures stay up until the new ones are taken.
	for (TPair<uint32, FMugshot>& Entry : Mugshots)
	{
		Entry.Value.Signature = 0;
		Entry.Value.RetryAt = 0.0;
		Entry.Value.Failures = 0;
	}
	EndMugshotJob();
	NextMugshotCheck = 0.0;
	bMugshotsDue = true;
}

int32 UColonyHudSubsystem::SaveMugshots(const FString& Dir)
{
	IFileManager::Get().MakeDirectory(*Dir, true);
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	int32 Saved = 0;
	for (const TPair<uint32, FMugshot>& Entry : Mugshots)
	{
		UTextureRenderTarget2D* Target = Entry.Value.Target;
		FTextureRenderTargetResource* Resource = Target ? Target->GameThread_GetRenderTargetResource() : nullptr;
		TArray<FColor> Pixels;
		if (!Resource || !Resource->ReadPixels(Pixels) || Pixels.Num() != Target->SizeX * Target->SizeY)
		{
			continue;
		}
		for (FColor& P : Pixels)
		{
			P.A = 255;
		}
		FString Name = FString::Printf(TEXT("pawn%u"), Entry.Key);
		if (Sim)
		{
			if (const colony::Colonist* Colonist = Sim->colonistOf(static_cast<colony::Entity>(Entry.Key)); Colonist && !Colonist->nickName.empty())
			{
				Name = FString(UTF8_TO_TCHAR(Colonist->nickName.c_str()));
			}
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Target->SizeX, Target->SizeY, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
		if (FFileHelper::SaveArrayToFile(Png, *FPaths::Combine(Dir, Name + TEXT(".png"))))
		{
			++Saved;
		}
	}
	return Saved;
}

void UColonyHudSubsystem::EndMugshotJob()
{
	if (MugshotDouble)
	{
		MugshotDouble->Destroy();
	}
	MugshotDouble = nullptr;
	MugshotJobKey = 0;
	MugshotJobSignature = 0;
	MugshotJobTries = 0;
	bMugshotPosed = false;
}

bool UColonyHudSubsystem::EnsureMugshotStudio()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	if (!MugshotActor)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		MugshotActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(MugStudioAt), Params);
		if (!MugshotActor)
		{
			return false;
		}
		USceneComponent* Root = NewObject<USceneComponent>(MugshotActor, TEXT("MugshotRoot"));
		MugshotActor->SetRootComponent(Root);
		Root->RegisterComponent();
		// The studio's lights (key from the front left and above, a softer fill from the front right, a rim from behind
		// above), lighting channel 2 only: the double is on that channel alone, so neither the sun, the moon, a lamp nor the
		// sky reaches it, and a face looks the same at noon and midnight, indoors and out.
		const auto AddLight = [this, Root](const TCHAR* Name, float Candelas)
		{
			UPointLightComponent* Light = NewObject<UPointLightComponent>(MugshotActor, Name);
			Light->SetupAttachment(Root);
			Light->SetIntensityUnits(ELightUnits::Candelas);
			Light->SetIntensity(Candelas);
			Light->SetAttenuationRadius(600.0f);
			Light->SetSourceRadius(25.0f);
			Light->SetSoftSourceRadius(40.0f);
			Light->SetCastShadows(false);
			Light->LightingChannels.bChannel0 = false;
			Light->LightingChannels.bChannel2 = true;
			Light->RegisterComponent();
		};
		AddLight(TEXT("MugKey"), 9.0f);
		AddLight(TEXT("MugFill"), 4.0f);
		AddLight(TEXT("MugRim"), 5.0f);

		MugshotCapture = NewObject<USceneCaptureComponent2D>(MugshotActor, TEXT("MugCapture"));
		MugshotCapture->SetupAttachment(Root);
		MugshotCapture->RegisterComponent();
		MugshotCapture->bCaptureEveryFrame = false;
		MugshotCapture->bCaptureOnMovement = false;
		MugshotCapture->FOVAngle = MugFov;
		MugshotCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		MugshotCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		MugshotCapture->ShowFlags.SetAtmosphere(false);
		MugshotCapture->ShowFlags.SetFog(false);
		MugshotCapture->ShowFlags.SetVolumetricFog(false);
		MugshotCapture->ShowFlags.SetMotionBlur(false);
		MugshotCapture->ShowFlags.SetEyeAdaptation(false);
		MugshotCapture->ShowFlags.SetBloom(false);
		MugshotCapture->ShowFlags.SetSkyLighting(false);
		MugshotCapture->ShowFlags.SetAmbientOcclusion(false);
		MugshotCapture->ShowFlags.SetDynamicShadows(false);
		MugshotCapture->ShowFlags.SetLensFlares(false);
		MugshotCapture->ShowFlags.SetDepthOfField(false);
		// Its own fixed exposure and no Lumen: nothing but the studio's three lights.
		FPostProcessSettings& Post = MugshotCapture->PostProcessSettings;
		MugshotCapture->PostProcessBlendWeight = 1.0f;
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
	if (!MugshotScratch)
	{
		MugshotScratch = NewObject<UTextureRenderTarget2D>(this);
		MugshotScratch->RenderTargetFormat = RTF_RGBA8;
		MugshotScratch->ClearColor = MugBackdrop;
		MugshotScratch->InitAutoFormat(MugSize, MugSize);
		MugshotScratch->UpdateResourceImmediate(true);
	}
	return MugshotCapture != nullptr;
}

void UColonyHudSubsystem::UpdateMugshots(USimSubsystem& Bridge)
{
	// Only in the overseer view, where the colonist bar shows them (and never in the walking view's fights).
	if (!IsOverseerActive())
	{
		return;
	}
	if (MugshotDouble || MugshotJobKey != 0)
	{
		TickMugshotJob(Bridge);
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (Now < NextMugshotCheck)
	{
		return;
	}
	NextMugshotCheck = Now + 0.25;
	UWorld* World = GetWorld();
	USimPawnSubsystem* Pawns = World ? World->GetSubsystem<USimPawnSubsystem>() : nullptr;
	if (!Pawns || !Pawns->AreAssetsLoaded())
	{
		return;
	}
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	bool bDue = false;
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category != colony::ThingCategory::Pawn || View.dead || View.faction != 1 || !Sim.colonistOf(View.id))
		{
			continue;
		}
		const ASimPawnActor* Actor = Pawns->FindPawn(View.id);
		if (!Actor || !MugSourceReady(*Actor))
		{
			bDue = bDue || !Mugshots.Contains(static_cast<uint32>(entt::to_integral(View.id)));
			continue;
		}
		const uint32 Key = static_cast<uint32>(entt::to_integral(View.id));
		// What the copy will be built from: the sim's look and clothes, and what the drawn pawn has on now.
		const uint64 Signature = MugLookSignature(Snapshot, View) ^ (Actor->GetApparelKey() * 0x100000001B3ull) ^ MugTextHash(Actor->GetAppliedCreatorLook()) ^
			(MugTextHash(Actor->GetLooks().MakeHuman) << 1);
		FMugshot& Shot = Mugshots.FindOrAdd(Key);
		if (Shot.Target && Shot.Signature == Signature)
		{
			continue;
		}
		if (Now < Shot.RetryAt)
		{
			bDue = true;
			continue;
		}
		// One at a time: this one now, the next at the next check.
		MugshotJobKey = Key;
		MugshotJobSignature = Signature;
		MugshotJobStarted = Now;
		MugshotJobReadyAt = 0.0;
		MugshotJobTries = 0;
		bMugshotPosed = false;
		bMugshotsDue = true;
		TickMugshotJob(Bridge);
		return;
	}
	bMugshotsDue = bDue;
}

void UColonyHudSubsystem::TickMugshotJob(USimSubsystem& Bridge)
{
	UWorld* World = GetWorld();
	USimPawnSubsystem* Pawns = World ? World->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const colony::Entity Pawn = static_cast<colony::Entity>(MugshotJobKey);
	ASimPawnActor* Source = Pawns ? Pawns->FindPawn(Pawn) : nullptr;
	const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Pawn);
	if (!Pawns || !Source || !View || View->dead || !MugSourceReady(*Source) || !EnsureMugshotStudio())
	{
		EndMugshotJob();
		return;
	}
	const double Now = FPlatformTime::Seconds();
	const FVector Spot = MugStudioAt;
	const float Yaw = 0.0f;  // facing +X, the camera in front of it
	if (!MugshotDouble)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		MugshotDouble = World->SpawnActor<ASimPawnActor>(Spot, FRotator(0.0, Yaw, 0.0), Params);
		if (!MugshotDouble)
		{
			EndMugshotJob();
			return;
		}
		MugshotDouble->Setup(*Pawns, colony::kNoEntity, 400.0f, false);
		MugshotDouble->SetDetail(ESimPawnDetail::Full, 0.0f);
		MugshotDouble->ApplyLooks(*Pawns, Source->GetLooks());
		MugshotJobStarted = Now;
	}
	ASimPawnActor& Double = *MugshotDouble;
	Double.SetActorLocationAndRotation(Spot, FRotator(0.0, Yaw, 0.0));
	if (!Source->GetAppliedCreatorLook().IsEmpty())
	{
		Double.ApplyCreatorLook(Source->GetAppliedCreatorLook());
	}
	if (Double.GetMakeHumanMesh() || Source->GetLooks().MakeHuman.IsEmpty())
	{
		if (!Double.HasApparel() || Double.GetApparelKey() != Source->GetApparelKey())
		{
			Double.ApplyApparel(*Pawns, Source->GetApparel(), Source->GetApparelKey());
		}
	}
	Double.SyncGarmentMorphs();
	// The double is drawn only into the studio's camera, never on screen, so a body that ticks its pose only when it is
	// rendered would never pose (and a skeletal mesh with no pose draws nothing): the mannequin body of a colonist with no
	// MakeHuman body came out black every time (PC 2026-12-11, the smoke's slave Sprocket). Every mesh poses always.
	{
		TInlineComponentArray<USkeletalMeshComponent*> Skinned(&Double);
		for (USkeletalMeshComponent* Skin : Skinned)
		{
			Skin->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
		// No MakeHuman body (and the double never has a MetaHuman): the mannequin is the body, so it is shown.
		if (!Double.GetMakeHumanMesh() && Double.GetBody() && !Double.GetBody()->IsVisible())
		{
			Double.GetBody()->SetVisibility(true, false);
		}
	}
	// Standing still, facing ahead: no walk, no turn, no hit layer.
	if (USimPawnAnimInstance* Anim = Double.GetAnim())
	{
		FSimPawnAnimInputs& In = Anim->Inputs;
		In.Location = Spot;
		In.Yaw = Yaw;
		In.Velocity = FVector::ZeroVector;
		In.CruiseSpeed = 400.0f;
		In.Detail = ESimPawnDetail::Full;
		In.bTeleported = !bMugshotPosed;
		In.bHoldFacing = false;
		In.bStandTwist = false;
		In.bTurnFeet = false;
		In.bLegsFromClip = false;
		In.bHitLayer = false;
		In.Route.Reset();
		// One pose for every picture: the neutral idle held still at its first frame (no breathing, no weight shift).
		if (!bMugshotPosed)
		{
			for (const TCHAR* Path : MugIdlePaths)
			{
				UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
				if (!Clip || Clip->GetPlayLength() <= 0.1f)
				{
					continue;
				}
				if (UAnimMontage* Montage = Anim->PlaySlotAnimationAsDynamicMontage(Clip, FAnimSlotGroup::DefaultSlotName, 0.0f, 0.0f, 1.0f, 100000))
				{
					Anim->Montage_SetPosition(Montage, 0.0f);
					Anim->Montage_Pause(Montage);
					bMugshotPosed = true;
				}
				break;
			}
			bMugshotPosed = true;  // no clip: the animation's own standing pose
		}
	}
	// Seen by the studio's lights alone, and only by the studio's camera.
	TArray<AActor*> Shown;
	Shown.Add(&Double);
	Double.GetAttachedActors(Shown, false, true);
	for (AActor* Actor : Shown)
	{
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

	// Built and settled: the MakeHuman body (if the colonist has one) and its clothes on, a couple of seconds for hair and
	// soft bones to come to rest, then the textures streamed in full.
	const double Age = Now - MugshotJobStarted;
	const bool bBuilt = (Source->GetLooks().MakeHuman.IsEmpty() || Double.GetMakeHumanMesh()) && Double.HasApparel() &&
		(Source->GetAppliedCreatorLook().IsEmpty() || Double.GetAppliedCreatorLook() == Source->GetAppliedCreatorLook());
	if ((!bBuilt && Age < MugGiveUpSeconds) || Age < MugSettleSeconds)
	{
		return;
	}
	if (MugshotJobReadyAt <= 0.0)
	{
		MugshotJobReadyAt = Now;
		Double.PrestreamTextures(5.0f, true);
		return;
	}
	if (Now - MugshotJobReadyAt < MugStreamSeconds)
	{
		return;
	}

	// The camera straight in front of the face at eye height (sneed 2026-11-26: "close up camera infront of their face"):
	// the head bone is the top of the neck, so the face's middle is MugLift above it.
	USkeletalMeshComponent* Mesh = Double.GetMakeHumanMesh() ? Double.GetMakeHumanMesh() : Double.GetBody();
	const float BodyScale = Double.GetBodyScale();
	FVector Head = Spot + FVector(0.0f, 0.0f, 160.0f * BodyScale);
	FVector Forward = Double.GetActorForwardVector();
	const int32 HeadBone = Mesh ? Mesh->GetBoneIndex(TEXT("head")) : INDEX_NONE;
	if (HeadBone != INDEX_NONE && Mesh->GetSkeletalMeshAsset())
	{
		Head = Mesh->GetBoneLocation(TEXT("head")) + FVector(0.0f, 0.0f, MugLift * BodyScale);
		// Level and square to where the face looks in this pose, so the picture is front on even if the idle turns the head.
		const FTransform RefHead = FAnimationRuntime::GetComponentSpaceTransformRefPose(Mesh->GetSkeletalMeshAsset()->GetRefSkeleton(), HeadBone);
		const FQuat HeadWorld = Mesh->GetBoneQuaternion(TEXT("head"), EBoneSpaces::WorldSpace);
		const FVector FaceInComponent = Mesh->GetComponentQuat().Inverse().RotateVector(Double.GetActorForwardVector());
		FVector Face = HeadWorld.RotateVector(RefHead.GetRotation().Inverse().RotateVector(FaceInComponent));
		Face.Z = 0.0f;
		if (Face.Normalize() && FVector::DotProduct(Face, Double.GetActorForwardVector()) > 0.7f)
		{
			Forward = Face;
		}
	}
	// What the camera can see of the double: every drawn part's bounds together.
	FBox Drawn(ForceInit);
	int32 DrawnParts = 0;
	for (AActor* Actor : Shown)
	{
		TInlineComponentArray<UPrimitiveComponent*> Parts(Actor);
		for (UPrimitiveComponent* Part : Parts)
		{
			if (Part->IsRegistered() && Part->IsVisible() && Cast<UMeshComponent>(Part))
			{
				Drawn += Part->Bounds.GetBox();
				++DrawnParts;
			}
		}
	}
	// After a blank, framed from the drawn body itself instead of the head bone: the top of it, where the head is.
	if (MugshotJobTries >= 2 && Drawn.IsValid && Drawn.GetSize().Z > 50.0)
	{
		const FVector Centre = Drawn.GetCenter();
		Head = FVector(Centre.X, Centre.Y, Drawn.Max.Z - 0.065 * Drawn.GetSize().Z);
		Forward = Double.GetActorForwardVector();
	}
	const FVector Eye = Head + Forward * (MugDistance * BodyScale);
	MugshotCapture->SetWorldLocationAndRotation(Eye, (Head - Eye).Rotation());
	// The lights stand round the face, the same way for every picture.
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
	const float LightScale = FMath::Max(0.0f, GMugLight.GetValueOnGameThread());
	TInlineComponentArray<UPointLightComponent*> Lights(MugshotActor);
	for (UPointLightComponent* Light : Lights)
	{
		const FString Name = Light->GetName();
		if (Name == TEXT("MugKey"))
		{
			Light->SetWorldLocation(Head + Forward * 110.0f - Right * 80.0f + FVector(0.0, 0.0, 60.0));
			Light->SetIntensity(9.0f * LightScale);
		}
		else if (Name == TEXT("MugFill"))
		{
			Light->SetWorldLocation(Head + Forward * 120.0f + Right * 100.0f + FVector(0.0, 0.0, 10.0));
			Light->SetIntensity(4.0f * LightScale);
		}
		else if (Name == TEXT("MugRim"))
		{
			Light->SetWorldLocation(Head - Forward * 90.0f + Right * 50.0f + FVector(0.0, 0.0, 70.0));
			Light->SetIntensity(5.0f * LightScale);
		}
	}
	MugshotCapture->PostProcessSettings.AutoExposureBias = GMugExposure.GetValueOnGameThread();
	MugshotCapture->ShowOnlyActors.Reset();
	for (AActor* Actor : Shown)
	{
		MugshotCapture->ShowOnlyActors.Add(Actor);
	}

	// First into the scratch picture, checked: a blank (nothing drawn, or black) is never shown, it is tried again.
	MugshotCapture->TextureTarget = MugshotScratch;
	MugshotCapture->CaptureScene();
	const float Filled = MugFilledShare(*MugshotScratch);
	FMugshot& Shot = Mugshots.FindOrAdd(MugshotJobKey);
	if (Filled < 0.2f)
	{
		++MugshotJobTries;
		UE_LOG(LogTemp, Warning, TEXT("Mugshot of %u came out blank (%.0f%% filled), try %d: %s, mesh %s %s, head %s (stand %s), %d drawn parts in %s"),
			MugshotJobKey, Filled * 100.0f, MugshotJobTries, Double.GetMakeHumanMesh() ? TEXT("MakeHuman") : TEXT("mannequin"),
			Mesh && Mesh->GetSkeletalMeshAsset() ? *Mesh->GetSkeletalMeshAsset()->GetName() : TEXT("none"),
			Mesh && Mesh->IsVisible() ? TEXT("shown") : TEXT("hidden"), *Head.ToCompactString(), *Spot.ToCompactString(), DrawnParts,
			*Drawn.ToString());
		if (MugshotJobTries == 1)
		{
			// The blank itself, for looking at later (Saved/Mugshots/blank_<pawn>.png).
			FTextureRenderTargetResource* Resource = MugshotScratch->GameThread_GetRenderTargetResource();
			TArray<FColor> Pixels;
			if (Resource && Resource->ReadPixels(Pixels) && Pixels.Num() == MugSize * MugSize)
			{
				for (FColor& P : Pixels)
				{
					P.A = 255;
				}
				TArray64<uint8> Png;
				FImageUtils::PNGCompressImageArray(MugSize, MugSize, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
				const FString Dir = FPaths::ProjectSavedDir() / TEXT("Mugshots");
				IFileManager::Get().MakeDirectory(*Dir, true);
				FFileHelper::SaveArrayToFile(Png, *(Dir / FString::Printf(TEXT("blank_%u.png"), MugshotJobKey)));
			}
		}
		if (MugshotJobTries < 6)
		{
			MugshotJobReadyAt = Now;  // half a second and again
			return;
		}
		Shot.Failures += 1;
		Shot.RetryAt = Now + 20.0 * Shot.Failures;
		EndMugshotJob();
		return;
	}
	if (!Shot.Target)
	{
		UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(this);
		Target->RenderTargetFormat = RTF_RGBA8;
		Target->ClearColor = MugBackdrop;
		// Mips: the portrait is drawn at about a fifth of the picture's size, which without them sparkles (PC 2026-11-26).
		Target->bAutoGenerateMips = true;
		Target->MipsSamplerFilter = TF_Trilinear;
		Target->InitAutoFormat(MugSize, MugSize);
		Target->UpdateResourceImmediate(true);
		Shot.Target = Target;
		MugshotTargets.Add(Target);
	}
	// The double holds still, so the same picture again, now into the colonist's own.
	MugshotCapture->TextureTarget = Shot.Target;
	MugshotCapture->CaptureScene();
	Shot.Grey = nullptr;
	Shot.Signature = MugshotJobSignature;
	Shot.MadeAt = Now;
	Shot.Failures = 0;
	Shot.RetryAt = 0.0;
	++Stats.MugshotsMade;
	UE_LOG(LogTemp, Display, TEXT("Mugshot of %u taken (%.0f%% filled, %.1f s)"), MugshotJobKey, Filled * 100.0f, Now - MugshotJobStarted);
	EndMugshotJob();
	NextMugshotCheck = 0.0;  // the next one at once
}

namespace
{
	FAutoConsoleCommandWithWorld GMugRetakeCommand(TEXT("Hud.RetakeMugshots"), TEXT("Takes every colonist's mugshot again."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr)
			{
				Hud->RetakeMugshots();
			}
		}));
	FAutoConsoleCommandWithWorld GMugSaveCommand(TEXT("Hud.SaveMugshots"), TEXT("Writes every colonist's mugshot to Saved/Mugshots/<name>.png."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr)
			{
				const int32 Saved = Hud->SaveMugshots(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Mugshots")));
				UE_LOG(LogTemp, Display, TEXT("Saved %d mugshots"), Saved);
			}
		}));
}
