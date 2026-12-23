#include "SmokeTest.h"

#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "CreatorPeople.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GroomComponent.h"
#include "GroomAsset.h"
#include "TextureResource.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "StrandHair.h"

namespace
{
	constexpr int32 HairRuleSize = 256;
	constexpr int32 HairRulePixels = HairRuleSize * HairRuleSize;

	struct FHairRuleRun
	{
		TWeakObjectPtr<ASimPawnActor> Subject;
		TWeakObjectPtr<ASimPawnActor> Partner;
		TWeakObjectPtr<UGroomAsset> Expected;
		TWeakObjectPtr<USceneCaptureComponent2D> Capture;
		TArray<FColor> Sheet, Previous, Bare;
		TArray<uint8> Mask;
		TArray<float> FaceSamples;  // eye-to-mouth box share covered by hair, each paired frame the head was upright and steady
		FQuat LastHead = FQuat::Identity;
		bool bHeadSeen = false;
		float UprightFor = 0;  // seconds the head has been upright and steady
		int32 Frames = 0, Resets = 0, PeakPixels = 0, Clip = -1;
		float Walk = 0, Peak = 0, Late = 0, Face = 0;
		double Noise = 0, Baseline = 0;
		int32 StillPairs = 0, LatePairs = 0;
		bool bStopped = false, bCards = false, bReturned = false;
	};

	const FVector HairRuleOrigin(300000, 0, 500);

	void HairRuleDress(ASimPawnActor& Subject, USimPawnSubsystem& Pawns, bool bDress)
	{
		FSimPawnApparel Clothes;
		if (bDress)
		{
			for (const TCHAR* Cut : {TEXT("ShirtStriped"), TEXT("TacticalVest")})
			{
				FSimWornPiece& Piece = Clothes.Pieces.AddDefaulted_GetRef();
				Piece.Item = Clothes.Pieces.Num();
				Piece.Cuts.Add(Cut);
			}
		}
		Subject.ApplyApparel(Pawns, Clothes, bDress ? 2 : 1);
	}

	// Change only the capture's hidden list. Hiding a live groom itself would restart Niagara.
	bool HairRuleRead(USceneCaptureComponent2D& Capture, TArray<FColor>& Pixels)
	{
		Capture.CaptureScene();
		if (!Capture.TextureTarget->GameThread_GetRenderTargetResource()->ReadPixels(Pixels) || Pixels.Num() != HairRulePixels)
		{
			return false;
		}
		for (FColor& Pixel : Pixels)
		{
			Pixel.A = 255;
		}
		return true;
	}

	void HairRuleTile(FHairRuleRun& Run, int32 Tile, const TArray<FColor>& Image)
	{
		for (int32 Y = 0; Y < HairRuleSize; ++Y)
		{
			FMemory::Memcpy(&Run.Sheet[(Y * 5 + Tile) * HairRuleSize], &Image[Y * HairRuleSize], HairRuleSize * sizeof(FColor));
		}
	}

	int32 HairRuleDifference(FColor A, FColor B)
	{
		return FMath::Abs(A.R - B.R) + FMath::Abs(A.G - B.G) + FMath::Abs(A.B - B.B);
	}

	void HairRuleMeasure(FHairRuleRun& Run, TArray<FColor>& With, TArray<FColor>& Without, bool bLate, bool bStill, bool bUpright)
	{
		int32 Covered = 0, Count = 0, Changed = 0, Total = 0, Delta = 0, Base = 0;
		for (int32 I = 0; I < HairRulePixels; ++I)
		{
			const int32 X = I % HairRuleSize, Y = I / HairRuleSize;
			const bool bHair = HairRuleDifference(With[I], Without[I]) > 60;
			// 40 cm square centred on the eyes. From 2 cm above them through the mouth.
			Covered += bHair && X >= 96 && X < 160 && Y >= 115 && Y < 173;
			Count += bHair;
			if (Run.Frames && (bHair || Run.Mask[I]))
			{
				++Total;
				Changed += bHair != (Run.Mask[I] != 0);
				Delta += HairRuleDifference(With[I], Run.Previous[I]);
				Base += HairRuleDifference(Without[I], Run.Bare[I]);
			}
			Run.Mask[I] = bHair;
		}
		Run.Face = FMath::Max(Run.Face, Covered / (64.f * 58.f));
		if (bUpright)
		{
			Run.FaceSamples.Add(Covered / (64.f * 58.f));
		}
		Run.PeakPixels = FMath::Max(Run.PeakPixels, Count);
		if (Total > 0)
		{
			const float Motion = static_cast<float>(Changed) / Total;
			Run.Peak = FMath::Max(Run.Peak, Motion);
			if (bLate)
			{
				++Run.LatePairs;
				Run.Late = FMath::Max(Run.Late, Motion);
			}
			if (bStill)
			{
				Run.Noise += Delta / (3.0 * Total);
				Run.Baseline += Base / (3.0 * Total);
				++Run.StillPairs;
			}
		}
		++Run.Frames;
		Run.Previous = MoveTemp(With);
		Run.Bare = MoveTemp(Without);
	}
}

void USmokeTestSubsystem::BuildHairPhases()
{
	const TSharedRef<FHairRuleRun> Run = MakeShared<FHairRuleRun>();
	FPhase Boot;
	Boot.Name = TEXT("hair_load");
	Boot.WarmupSeconds = 1;
	Boot.MeasureSeconds = 1;
	Boot.Setup = [this]()
	{
		IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir() / TEXT("Smoke/hair")), true);
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 96;
		Options.bFlatMap = true;
		if (!GetWorld()->GetSubsystem<USimSubsystem>()->StartSim(Options))
		{
			Fail(TEXT("hair: could not start sim"));
		}
	};
	Phases.Add(MoveTemp(Boot));

	struct FHairRuleSubject { FString Label; bool bFemale; bool bDressed; bool bStress; };
	const FHairRuleSubject Subjects[] = {
		{TEXT("Long"), true, true, true}, {TEXT("Long"), true, false, true}, {TEXT("Long with bangs"), true, true, false},
		{TEXT("Pigtails"), true, true, false}, {TEXT("Braid"), true, true, false}, {TEXT("Bob"), true, true, false},
		{TEXT("Pixie"), true, true, false}, {TEXT("Messy"), true, true, false}, {TEXT("Short"), false, true, false},
		{TEXT("Low ponytail"), false, true, false}, {TEXT("Layered"), false, true, false}
	};
	struct FHairRuleScene { FString Key; float Duration; FString Clip; };
	const FHairRuleScene Scenes[] = {
		{TEXT("walk"), 2, TEXT("ActionAdventure/A_ActionAdventureWalking")}, {TEXT("idle"), 7, TEXT("ActionAdventure/A_ActionAdventureIdle")},
		{TEXT("run"), 2, TEXT("ActionAdventure/A_ActionAdventureRunning")}, {TEXT("sprint"), 2, TEXT("Magic/A_ProMagicStandingSprintForward")},
		{TEXT("turn"), 2, {}}, {TEXT("roll"), 2, TEXT("Falls/A_FallingToRoll")},
		{TEXT("jump"), 2, TEXT("ActionAdventure/A_ActionAdventureJumpingUp")}, {TEXT("light"), 2, TEXT("Fighting/A_LeadJab")},
		{TEXT("heavy"), 2, TEXT("Fighting/A_TwoHandHackLow")}, {TEXT("stagger"), 2, TEXT("Injured/A_HitReaction")},
		{TEXT("ragdoll"), 4, {}}, {TEXT("carried"), 2, {}}, {TEXT("carrying"), 2, TEXT("ActionAdventure/A_ActionAdventureWalking")},
		{TEXT("bow"), 2, TEXT("Magic/A_ProMagicStandingIdleToCrouch")}, {TEXT("warp"), 2, {}},
		{TEXT("outfit"), 2, {}}, {TEXT("pause"), 3, {}}, {TEXT("distance"), 4, {}}
	};

	// -HairOnly=Low_ponytail,Layered: only those subjects (labels with _ for spaces), for tuning runs on the PC.
	FString HairOnlyText;
	TArray<FString> HairOnly;
	if (FParse::Value(FCommandLine::Get(), TEXT("HairOnly="), HairOnlyText, /*bShouldStopOnSeparator=*/false))
	{
		HairOnlyText.ParseIntoArray(HairOnly, TEXT(","));
	}
	for (const FHairRuleSubject& Person : Subjects)
	{
		if (!HairOnly.IsEmpty() && !HairOnly.Contains(Person.Label.Replace(TEXT(" "), TEXT("_"))))
		{
			continue;
		}
		for (const FHairRuleScene& Scene : Scenes)
		{
			const FString Key = Scene.Key;
			const bool bFirst = Key == TEXT("walk");
			if (!Person.bStress && !bFirst && Key != TEXT("idle") && Key != TEXT("bow"))
			{
				continue;
			}
			FPhase Phase;
			Phase.Name = Person.Label.Replace(TEXT(" "), TEXT("_")) + (Person.bDressed ? TEXT("_vest_") : TEXT("_bare_")) + Key;
			const FString Title = Phase.Name;
			const float Warm = bFirst ? 3.f : 0.4f;
			const float Active = Scene.Duration;
			Phase.WarmupSeconds = Warm;
			Phase.MeasureSeconds = Active + 2.1f;
			Phase.ScreenshotAt = 1000; // write the five-frame sheet instead
			// A frozen frame (2-6 s on a busy PC) moves the scene's clock 0.1 s at most: the scenes are 2-7 s long and a
			// skipped one gave "no samples", a hard fail that says nothing about the hair. The phase then runs a little
			// longer in real time; the 840 s timeout has room for several.
			Phase.MaxFrameStep = 0.1f;
			Phase.Setup = [=, this]()
			{
				USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
				if (bFirst)
				{
					if (Run->Subject.IsValid())
					{
						Run->Subject->Destroy();
					}
					Run->Walk = 0;
					ASimPawnActor* Actor = GetWorld()->SpawnActor<ASimPawnActor>(HairRuleOrigin, FRotator::ZeroRotator);
					Run->Subject = Actor;
					if (!Actor || !Pawns->AreAssetsLoaded())
					{
						Fail(Title + TEXT(" missing pawn assets"));
						return;
					}
					Actor->Setup(*Pawns, {}, 150.f, false);
					Actor->SetDetail(ESimPawnDetail::Full, 0);
					CreatorPeople::FLook Look;
					Look.Seed = CreatorPeople::kDefaultSeed;
					Look.bFemale = Person.bFemale;
					for (int32 I = 0; I < CreatorPeople::HairStyleCount(); ++I)
					{
						if (CreatorPeople::HairStyleLabel(I) == Person.Label)
						{
							Look.Values.Add(TEXT("hairStyle"), static_cast<float>(I));
						}
					}
					Actor->ApplyLooks(*Pawns, CreatorPeople::LooksFor(Look, FSimPawnLooks{}));
					Run->Expected = StrandHairFindGrown(Actor->GetLooks().MakeHuman, Person.Label);
					if (!Look.Values.Contains(TEXT("hairStyle")) || !CreatorPeople::Apply(Look, *Actor))
					{
						Fail(Title + TEXT(" missing creator style"));
						return;
					}
					HairRuleDress(*Actor, *Pawns, Person.bDressed);
					if (Person.bDressed && Actor->GetGarmentCuts().Num() < 2)
					{
						Fail(Title + TEXT(" missing shirt or vest"));
					}
					USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>(Actor);
					Run->Capture = Capture;
					Capture->bCaptureEveryFrame = false;
					Capture->bCaptureOnMovement = false;
					Capture->ProjectionType = ECameraProjectionMode::Orthographic;
					Capture->OrthoWidth = 40;
					Capture->CaptureSource = SCS_FinalColorLDR;
					Capture->ShowFlags.SetMotionBlur(false);
					Capture->ShowFlags.SetTemporalAA(false);
					Capture->ShowFlags.SetEyeAdaptation(false);
					Capture->ShowFlags.SetDynamicShadows(false);
					Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
					Capture->TextureTarget->InitCustomFormat(HairRuleSize, HairRuleSize, PF_B8G8R8A8, false);
					Capture->RegisterComponent();
				}
				if (Run->Subject.IsValid())
				{
					Run->Subject->SetActorLocationAndRotation(HairRuleOrigin, FRotator::ZeroRotator);
					Run->Subject->GetBody()->bPauseAnims = false;
				}
				ViewFrom(HairRuleOrigin + FVector(120, 0, 145), FRotator(0, 180, 0));
				Run->Frames = Run->PeakPixels = Run->StillPairs = Run->LatePairs = 0;
				Run->Face = Run->Peak = Run->Late = 0;
				Run->Noise = Run->Baseline = 0;
				Run->Clip = -1;
				Run->bStopped = Run->bCards = Run->bReturned = false;
				Run->Mask.Init(0, HairRulePixels);
				Run->FaceSamples.Reset();
				Run->bHeadSeen = false;
				Run->UprightFor = 0;
				Run->Sheet.Init(FColor::Black, 5 * HairRulePixels);
				Run->Resets = GetWorld()->GetSubsystem<UStrandHairSubsystem>()->GetHairResets();
			};
			Phase.OnFrame = [=, this]()
			{
				ASimPawnActor* Actor = Run->Subject.Get();
				USceneCaptureComponent2D* Capture = Run->Capture.Get();
				USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
				const float T = PhaseTime - Warm;
				if (!Mesh || !Capture || T < 0 || !Actor->GetAnim())
				{
					return;
				}
				const auto Play = [&](const FString& Path)
				{
					if (Path.IsEmpty())
					{
						return;
					}
					const FString ObjectPath = TEXT("/Game/Rim3D/Generated/Animations/Mixamo/") + Path + TEXT(".") + FPaths::GetCleanFilename(Path);
					UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *ObjectPath);
					if (!Seq || !Actor->GetAnim()->PlaySlotAnimationAsDynamicMontage(Seq, FAnimSlotGroup::DefaultSlotName, .1f, .1f, 1.f,
						Key == TEXT("light") ? 3 : Key == TEXT("idle") || Key == TEXT("walk") || Key == TEXT("run") || Key == TEXT("sprint") ? 12 : 1))
					{
						Fail(Title + TEXT(" cannot play ") + Path);
					}
				};
				if (Run->Clip < 0)
				{
					Run->Clip = 0;
					if (bFirst)
					{
						Run->Resets = GetWorld()->GetSubsystem<UStrandHairSubsystem>()->GetHairResets();
					}
					Play(Scene.Clip);
					if (Key == TEXT("pause"))
					{
						GetWorld()->GetSubsystem<USimSubsystem>()->SetSpeed(0);
					}
					if (Key == TEXT("stagger"))
					{
						Actor->PlayHitReaction(FVector(-1, 0, 0), 1);
					}
					if (Key == TEXT("ragdoll"))
					{
						Actor->StartRagdoll(FVector(140, 0, 80));
						if (!Actor->IsRagdoll())
						{
							Fail(Title + TEXT(" no ragdoll"));
						}
					}
					if (Key == TEXT("carried") || Key == TEXT("carrying"))
					{
						ASimPawnActor* Other = GetWorld()->SpawnActor<ASimPawnActor>(HairRuleOrigin, FRotator::ZeroRotator);
						Run->Partner = Other;
						if (Other)
						{
							Other->Setup(*GetWorld()->GetSubsystem<USimPawnSubsystem>(), {}, 150.f, false);
							ASimPawnActor* Passenger = Key == TEXT("carried") ? Actor : Other;
							Passenger->StartRagdoll(FVector::ZeroVector);
							Passenger->SetRagdollCarried(true);
							ASimPawnActor* Carrier = Passenger == Actor ? Other : Actor;
							Passenger->GetBody()->SetWorldLocationAndRotation(Carrier->GetBody()->GetSocketLocation(TEXT("spine_03")) + FVector(-35, 0, 0),
								FRotator(0, 90, 0));
							if (!Passenger->GlueRagdoll(Carrier->GetBody(), TEXT("spine_03")))
							{
								Fail(Title + TEXT(" carry failed"));
							}
						}
						else
						{
							Fail(Title + TEXT(" missing partner"));
						}
					}
				}
				if (T < Active)
				{
					if (Run->Partner.IsValid())
					{
						ASimPawnActor* Carrier = Key == TEXT("carried") ? Run->Partner.Get() : Actor;
						Carrier->SetActorLocationAndRotation(HairRuleOrigin + FVector(120*T, 0, 0), FRotator(-12, 45*T, 0));
					}
					const float Speed = Key == TEXT("walk") ? 140 : Key == TEXT("run") ? 350 : Key == TEXT("sprint") ? 650 : 0;
					if (Speed > 0)
					{
						Actor->SetActorLocation(HairRuleOrigin + FVector(Speed*T, 0, 0));
					}
					if (Key == TEXT("turn"))
					{
						const float Beat = T * 1.5f;
						const float Yaw = 180.f * (FMath::FloorToFloat(Beat) + FMath::Min(1.f, 3.f * FMath::Frac(Beat)));
						Actor->SetActorRotation(FRotator(0, Yaw, 0));
					}
					if (Key == TEXT("bow"))
					{
						Actor->GetAnim()->SetSpineBend(50.f);
					}
					if (Key == TEXT("jump"))
					{
						Actor->SetActorLocation(HairRuleOrigin + FVector(0, 0, 80 * FMath::Max(0.f, 1.f - FMath::Square(2*T-1))));
					}
					if (Key == TEXT("warp") && T >= .7f)
					{
						Actor->SetActorLocation(HairRuleOrigin + FVector(3000, 0, 0), false, nullptr, ETeleportType::TeleportPhysics);
					}
					if (Key == TEXT("outfit") && T >= .5f && !Run->Clip)
					{
						HairRuleDress(*Actor, *GetWorld()->GetSubsystem<USimPawnSubsystem>(), !Person.bDressed);
						++Run->Clip;
					}
					if (Key == TEXT("ragdoll") && T >= 1.5f && !Run->Clip)
					{
						Actor->StopRagdoll();
						Play(TEXT("Falls/A_GettingUp"));
						++Run->Clip;
					}
				}
				else if (!Run->bStopped)
				{
					Run->bStopped = true;
					Actor->GetAnim()->SetSpineBend(0);
					if (Run->Partner.IsValid())
					{
						ASimPawnActor* Passenger = Key == TEXT("carried") ? Actor : Run->Partner.Get();
						Passenger->UnglueRagdoll();
						Passenger->SetRagdollCarried(false);
						Passenger->StopRagdoll();
						Run->Partner->Destroy();
						Run->Partner.Reset();
					}
					if (Key == TEXT("pause"))
					{
						GetWorld()->GetSubsystem<USimSubsystem>()->SetSpeed(1);
					}
					Actor->GetAnim()->StopSlotAnimation(.15f, FAnimSlotGroup::DefaultSlotName);
				}
				const bool bStill = Key == TEXT("idle") && T >= 4 && T < 7;  // 4 s of idle, then 3 s held still
				Actor->GetBody()->bPauseAnims = bStill;
				const int32 Head = Mesh->GetBoneIndex(TEXT("head"));
				if (Head == INDEX_NONE)
				{
					return;
				}
				const FTransform Ref = FAnimationRuntime::GetComponentSpaceTransformRefPose(Mesh->GetSkeletalMeshAsset()->GetRefSkeleton(), Head);
				const FTransform Current = Mesh->GetSocketTransform(TEXT("head"));
				const FQuat Rotation = Current.GetRotation() * Ref.GetRotation().Inverse();
				const FVector Front = Rotation.GetAxisY();
				const FVector Up = Rotation.GetAxisZ();
				const FVector Eyes = Current.GetLocation() + Up * (Person.bFemale ? 2.8 : 3.8) + Front * 8;
				const float Distance = Key == TEXT("distance") ? FMath::Max(100.f, 2000.f - 500*T) : 100.f;
				ViewFrom(Eyes + Front * Distance, FRotationMatrix::MakeFromXZ(-Front, Up).Rotator());
				TArray<UGroomComponent*> Hair;
				Actor->GetComponents(Hair);
				Capture->ClearHiddenComponents();
				bool bShown = false;
				for (UGroomComponent* Groom : Hair)
				{
					bShown |= Groom->IsVisible() && Groom->GetAttachParent() == Mesh && Run->Expected.IsValid() && Groom->GroomAsset == Run->Expected.Get();
				}
				if (!bShown)
				{
					if (Key == TEXT("distance") && Distance > 1100)
					{
						Capture->OrthoWidth = 40;
						Capture->SetWorldLocationAndRotation(Eyes + Front * 100, FRotationMatrix::MakeFromXZ(-Front, Up).Rotator());
						TArray<FColor> Cards;
						if (HairRuleRead(*Capture, Cards))
						{
							HairRuleTile(*Run, 0, Cards);
						}
					}
					if (Key != TEXT("distance") || Distance > 1100)
					{
						Run->bCards = true;
					}
					return;
				}
				Run->bReturned |= Run->bCards && Distance <= 1000;
				if (Key == TEXT("distance") && Run->bCards && !Run->bReturned)
				{
					return;
				}
				const auto Point = [&](const FVector& Facing, float Width)
				{
					Capture->OrthoWidth = Width;
					Capture->SetWorldLocationAndRotation(Eyes + Facing*100 - Up*((Width-40)*.4), FRotationMatrix::MakeFromXZ(-Facing, Up).Rotator());
				};
				Point(Front, 40);
				TArray<FColor> With, Without;
				if (!HairRuleRead(*Capture, With))
				{
					Fail(Title + TEXT(" capture failed"));
					return;
				}
				for (UGroomComponent* Groom : Hair)
				{
					Capture->HideComponent(Groom);
				}
				if (!HairRuleRead(*Capture, Without))
				{
					Fail(Title + TEXT(" baseline failed"));
					return;
				}
				Capture->ClearHiddenComponents();
				const int32 Tile = Key == TEXT("distance") ? (T < Active ? 1 : 2) : (T < Active*.35f ? 0 : T < Active*.8f ? 1 : 2);
				HairRuleTile(*Run, Tile, With);
				if ((Tile == 1 && T <= Active*.55f) || (Key == TEXT("distance") && T >= Active && T < Active+.25f))
				{
					for (int32 J = 3; J < 5; ++J)
					{
						Point(J == 3 ? Rotation.GetAxisX() : -Front, 82);
						TArray<FColor> Review;
						if (HairRuleRead(*Capture, Review))
						{
							HairRuleTile(*Run, J, Review);
						}
						else
						{
							Fail(Title + TEXT(" review capture failed"));
						}
					}
				}
				// Hair hanging over a face that is upside down or on its side (a roll, a ragdoll, carried) is gravity, not a
				// fault, and so is hair swinging forward round a face bowed well down (shoulder-length hair does that on anyone): the
				// face rule holds while the head is within 25 degrees of upright (PC 2026-12-21: bow scenes counted heads 40 degrees down).
				// Nor while the head spins (the turn scene snaps 180 degrees in a fifth of a second): the capture can draw the
				// strands a frame behind the head, across a face they never cover (PC 2026-12-21, Long vest turn: face clear
				// in every picture, yet 13 percent "covered"). Upright and turning under 90 degrees a second counts.
				const float Dt = FMath::Max(GetWorld()->GetDeltaSeconds(), 1e-3f);
				const float Spin = Run->bHeadSeen ? FMath::RadiansToDegrees(Run->LastHead.AngularDistance(Rotation)) / Dt : 0.f;
				Run->LastHead = Rotation;
				Run->bHeadSeen = true;
				// And only once the head has been upright for a second: hair that fell forward in a bow takes a moment to fall
				// back as the body straightens, as anyone's does; the fault is hair that stays over the face (PC 2026-12-23:
				// layered hair's bow scored 1 to 11 percent run to run, all of it in the frames just after standing up).
				Run->UprightFor = Up.Z > 0.9 && Spin < 90.f ? Run->UprightFor + FMath::Min(Dt, 0.1f) : 0.f;
				HairRuleMeasure(*Run, With, Without, T >= Active + 1.5f, bStill && T > 4.1f, Run->UprightFor >= 1.f);
			};
			Phase.Verify = [=, this]()
			{
				if (bFirst)
				{
					Run->Walk = Run->Peak;
				}
				const int32 Resets = GetWorld()->GetSubsystem<UStrandHairSubsystem>()->GetHairResets() - Run->Resets;
				const float Limit = FMath::Clamp(3.f * Run->Walk, .12f, .45f);
				const double Mean = Run->Noise / FMath::Max(1, Run->StillPairs);
				const double Base = Run->Baseline / FMath::Max(1, Run->StillPairs);
				PhaseNumbers.Add(TEXT("resets"), Resets);
				PhaseNumbers.Add(TEXT("pairedFrames"), Run->Frames);
				PhaseNumbers.Add(TEXT("maxHairPixels"), Run->PeakPixels);
				// Sustained cover (the median over the scene's upright frames), not one flick of a strand across the eyes.
				TArray<float> FaceSorted = Run->FaceSamples;
				FaceSorted.Sort();
				const float FaceHeld = FaceSorted.IsEmpty() ? 0.f : FaceSorted[FaceSorted.Num() / 2];
				PhaseNumbers.Add(TEXT("faceFraction"), Run->Face);
				PhaseNumbers.Add(TEXT("faceHeld"), FaceHeld);
				PhaseNumbers.Add(TEXT("uprightFrames"), Run->FaceSamples.Num());
				PhaseNumbers.Add(TEXT("motion"), Run->Peak);
				PhaseNumbers.Add(TEXT("walk"), Run->Walk);
				PhaseNumbers.Add(TEXT("limit"), Limit);
				PhaseNumbers.Add(TEXT("after1_5s"), Run->Late);
				PhaseNumbers.Add(TEXT("stillChange"), Mean);
				PhaseNumbers.Add(TEXT("baseline"), Base);
				PhaseNumbers.Add(TEXT("latePairs"), Run->LatePairs);
				PhaseNumbers.Add(TEXT("stillPairs"), Run->StillPairs);
				PhaseNumbers.Add(TEXT("handover"), Run->bReturned ? 1 : 0);
				// Hard limits: a visible reset, hair over the face, or no samples at all. The motion, settle and stillness
				// limits come from the first PC run's numbers, so until then they are notes (picture sheets show them).
				if (Resets || Run->Frames < 5 || FaceHeld > .05f)
				{
					Fail(Title + TEXT(" hair reset, covered the face or gave no samples (see phase metrics)"));
				}
				else if (Run->PeakPixels < 100 || Run->Peak > Limit || Run->LatePairs < 2 || Run->Late > .08f ||
					(Key == TEXT("idle") && (Run->StillPairs < 3 || Mean > Base + 3)) || (Key == TEXT("distance") ? !Run->bReturned : Run->bCards))
				{
					Notes.Add(Title + FString::Printf(TEXT(": soft hair limit over (motion %.3f of %.3f, after 1.5 s %.3f, still change %.1f vs %.1f)"),
						Run->Peak, Limit, Run->Late, Mean, Base));
				}
				if (Run->Sheet.Num() == 5 * HairRulePixels)
				{
					TArray64<uint8> Png;
					FImageUtils::PNGCompressImageArray(5*HairRuleSize, HairRuleSize, TArrayView64<const FColor>(Run->Sheet.GetData(), Run->Sheet.Num()), Png);
					if (!FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("Smoke/hair") / (Title + TEXT(".png")))))
					{
						Fail(Title + TEXT(" cannot save sheet"));
					}
				}
			};
			Phases.Add(MoveTemp(Phase));
		}
	}
}
