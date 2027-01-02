// The harpy drawn on a pawn (docs/design/harpies.md): ASimPawnActor::SetHarpy and UpdateHarpy. The pawn stays the pawn; this
// only hangs legs and wings on its body and tells the skin and everything worn where the scales start. In the air its bones and
// wings are the flight pose's (docs/design/flight.md).
#include "PawnActor.h"

#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

#include "BodyCarrySubsystem.h"
#include "HarpyArt.h"
#include "KinArt.h"
#include "MakeHumanAnimInstance.h"
#include "MakeHumanArt.h"
#include "PawnFlightNode.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Snapshot.h"

#include <array>
#include <memory>

namespace
{
	/** How far a foot comes off the ground (cm) until its toes have closed, how far they close, and how quickly (per second). */
	constexpr float PawnHarpyLiftCm = 14.0f;
	constexpr float PawnHarpyLiftedToes = 0.85f;
	constexpr float PawnHarpySlackToes = 0.4f;  // sitting, lying or down
	constexpr float PawnHarpyToeSpeed = 12.0f;

	/** Seconds from the ground's animation to the pose of the air, and back; and until the wings are folded away again. */
	constexpr float PawnFlightInSeconds = 0.12f;
	/** Taking somebody up on foot: long since on both feet, a little forward. */
	constexpr float PawnLiftStoodSeconds = 9.0f;
	constexpr float PawnLiftPitch = 0.1f;
	constexpr float PawnFlightOutSeconds = 0.28f;
	constexpr float PawnFlightFoldSeconds = 0.8f;
	constexpr float PawnFlightCarrySpeed = 6.0f;
	/** The fluid flight: into its crouch, how long the landing keeps the body while it stands still, and the wings' folding. */
	constexpr float PawnFluidInSeconds = 0.16f;
	constexpr float PawnFluidStandSeconds = 0.90f;  // until the arms have swung out and the head is up
	constexpr float PawnFluidFoldSeconds = 1.1f;
	constexpr float PawnFluidStill = 0.2f;  // m/s
	constexpr float PawnFluidGroundLift = 1.5f;  // metres up from which her feet go by how the ground lies
	/** Steps of the sim to a second, and the longest look back the beat makes up for. */
	constexpr double PawnFlightStepsPerSecond = 30.0;
	constexpr double PawnFlightLongestLook = 0.25;

	TAutoConsoleVariable<int32> GPawnSoftFlight(SoftFlightVariable, 2,
		TEXT("How harpies fly (docs/design/flight.md). 0: the first flight exactly; 1: slower wing beats that roll out along the wing like a wave, the body loose under them; ")
		TEXT("2: the fluid one, every kind of flying easing into the next, with a leap and a landing of its own. Live."), ECVF_Default);

	/** The one poser (it holds the captured moves), made again when the game's data is. Game thread. */
	const colony::FlightPoser* PawnFlightPoser(const std::shared_ptr<const colony::DefDatabase>& Defs)
	{
		static std::weak_ptr<const colony::DefDatabase> MadeOf;
		static std::unique_ptr<colony::FlightPoser> Poser;
		if (Defs && MadeOf.lock() != Defs)
		{
			Poser = std::make_unique<colony::FlightPoser>(*Defs);
			MadeOf = Defs;
		}
		return Poser.get();
	}

	/** A toe's three shapes (tools/harpy/build_leg.py), in the order of colony::PoseToe. */
	struct FPawnHarpyToe
	{
		FName Open, Grip, Curl;
	};
	const FPawnHarpyToe PawnHarpyToeNames[colony::kPoseToes] = {
		{TEXT("HarpyToeMiddleOpen"), TEXT("HarpyToeMiddleGrip"), TEXT("HarpyToeMiddleCurl")},
		{TEXT("HarpyToeInnerOpen"), TEXT("HarpyToeInnerGrip"), TEXT("HarpyToeInnerCurl")},
		{TEXT("HarpyToeOuterOpen"), TEXT("HarpyToeOuterGrip"), TEXT("HarpyToeOuterCurl")},
		{TEXT("HarpyToeHindOpen"), TEXT("HarpyToeHindGrip"), TEXT("HarpyToeHindCurl")},
	};

	/** One toe from bent back (-1) through flat (0) to closed (1): two steps to closed, so it bends round a curve. */
	void PawnHarpySetToe(USkeletalMeshComponent& Leg, int32 Toe, float Shut)
	{
		const FPawnHarpyToe& Names = PawnHarpyToeNames[Toe];
		Leg.SetMorphTarget(Names.Open, FMath::Clamp(-Shut, 0.0f, 1.0f), false);
		Leg.SetMorphTarget(Names.Grip, FMath::Max(1.0f - FMath::Abs(Shut * 2.0f - 1.0f), 0.0f), false);
		Leg.SetMorphTarget(Names.Curl, FMath::Clamp(Shut * 2.0f - 1.0f, 0.0f, 1.0f), false);
	}

	float PawnHarpyToe(const USkeletalMeshComponent& Leg, int32 Toe)
	{
		const FPawnHarpyToe& Names = PawnHarpyToeNames[Toe];
		return 0.5f * Leg.GetMorphTarget(Names.Grip) + Leg.GetMorphTarget(Names.Curl) - Leg.GetMorphTarget(Names.Open);
	}

	struct FPawnHarpyColours
	{
		FLinearColor Main, Tip, Mark, Scales, Talons;
		float Bands, Spots, Fade, Gloss;
	};
	// Natural colourings (sRGB): red, hawk, raven, owl, teal, dove, kestrel.
	const FPawnHarpyColours PawnHarpySets[] = {
		{{0.79f, 0.37f, 0.42f}, {0.92f, 0.62f, 0.62f}, {0.38f, 0.13f, 0.15f}, {0.37f, 0.25f, 0.20f}, {0.14f, 0.12f, 0.11f}, 0.0f, 0.0f, 0.0f, 0.35f},
		{{0.48f, 0.35f, 0.25f}, {0.68f, 0.55f, 0.40f}, {0.24f, 0.15f, 0.10f}, {0.60f, 0.48f, 0.25f}, {0.10f, 0.09f, 0.08f}, 7.0f, 0.0f, 0.0f, 0.20f},
		{{0.11f, 0.12f, 0.18f}, {0.19f, 0.21f, 0.29f}, {0.05f, 0.05f, 0.09f}, {0.24f, 0.24f, 0.25f}, {0.08f, 0.08f, 0.08f}, 0.0f, 0.0f, 0.0f, 0.95f},
		{{0.81f, 0.77f, 0.71f}, {0.91f, 0.89f, 0.85f}, {0.44f, 0.37f, 0.29f}, {0.58f, 0.55f, 0.50f}, {0.25f, 0.23f, 0.22f}, 0.0f, 9.0f, 0.0f, 0.10f},
		{{0.19f, 0.40f, 0.45f}, {0.35f, 0.60f, 0.62f}, {0.15f, 0.15f, 0.22f}, {0.33f, 0.35f, 0.32f}, {0.19f, 0.19f, 0.19f}, 0.0f, 0.0f, 0.9f, 0.70f},
		{{0.63f, 0.65f, 0.69f}, {0.80f, 0.81f, 0.84f}, {0.25f, 0.26f, 0.30f}, {0.66f, 0.38f, 0.36f}, {0.16f, 0.14f, 0.14f}, 0.0f, 0.0f, 0.6f, 0.40f},
		{{0.62f, 0.38f, 0.24f}, {0.80f, 0.62f, 0.45f}, {0.18f, 0.14f, 0.13f}, {0.68f, 0.55f, 0.24f}, {0.10f, 0.09f, 0.09f}, 5.0f, 0.0f, 0.3f, 0.25f},
	};

	// A buzzard's: common, red-tailed, dark, pale (sRGB); no scales or talons to colour.
	const FPawnHarpyColours PawnButeosSets[] = {
		{{0.36f, 0.26f, 0.19f}, {0.62f, 0.52f, 0.41f}, {0.17f, 0.12f, 0.09f}, {}, {}, 8.0f, 0.0f, 0.0f, 0.18f},
		{{0.40f, 0.28f, 0.20f}, {0.66f, 0.36f, 0.20f}, {0.19f, 0.13f, 0.10f}, {}, {}, 3.0f, 0.0f, 0.35f, 0.22f},
		{{0.20f, 0.15f, 0.13f}, {0.34f, 0.29f, 0.27f}, {0.09f, 0.07f, 0.06f}, {}, {}, 6.0f, 0.0f, 0.0f, 0.35f},
		{{0.74f, 0.66f, 0.55f}, {0.87f, 0.82f, 0.74f}, {0.33f, 0.24f, 0.17f}, {}, {}, 5.0f, 6.0f, 0.5f, 0.15f},
	};

	FVector PawnHarpyLinear(const FLinearColor& Seen)
	{
		const FLinearColor C = FLinearColor::FromSRGBColor(Seen.ToFColor(false));
		return FVector(C.R, C.G, C.B);
	}

	/** Where the scales start on this mesh's own skeleton at rest, cm up. Each mesh has its own: a suit is made on the man. */
	float PawnHarpyLineCm(const USkeletalMesh* Mesh, float ScaleLine)
	{
		if (!Mesh)
		{
			return 0.0f;
		}
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		const int32 Foot = Ref.FindBoneIndex(TEXT("foot_l"));
		const int32 Calf = Ref.FindBoneIndex(TEXT("calf_l"));
		if (Foot == INDEX_NONE || Calf == INDEX_NONE)
		{
			return 0.0f;
		}
		const double Ankle = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Foot).GetLocation().Z;
		const double Knee = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Calf).GetLocation().Z;
		return static_cast<float>(FMath::Lerp(Ankle, Knee, static_cast<double>(FMath::Clamp(ScaleLine, 0.1f, 0.92f))));
	}

	template <typename T>
	T* PawnHarpyAsset(const TCHAR* Name)
	{
		return LoadObject<T>(nullptr, *MakeHumanAssetPath(HarpyFolder, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
}

void HarpyFeathersLikeHair(FHarpyLook& Look, const FLinearColor& Hair, int32 Seed)
{
	FRandomStream R(static_cast<int32>(HashCombine(GetTypeHash(Seed), 0x68616972u)));
	const float Shade = R.FRandRange(0.94f, 1.18f);
	const float Warm = R.FRandRange(-0.03f, 0.04f);
	const auto Kept = [](float V) { return FMath::Clamp(V, 0.0f, 0.95f); };
	const FLinearColor Main(Kept(Hair.R * Shade * (1.0f + Warm) + 0.015f), Kept(Hair.G * Shade + 0.012f), Kept(Hair.B * Shade * (1.0f - Warm) + 0.012f));
	const float Light = 0.30f * Main.R + 0.59f * Main.G + 0.11f * Main.B;
	const auto Mix = [](const FLinearColor& A, const FLinearColor& B, float T)
	{
		return FLinearColor(FMath::Lerp(A.R, B.R, T), FMath::Lerp(A.G, B.G, T), FMath::Lerp(A.B, B.B, T));
	};
	// Bleached towards the hair's own pale shade, not towards white: red hair goes to apricot, brown to sand.
	const float Most = FMath::Max3(Main.R, Main.G, FMath::Max(Main.B, 0.05f));
	const FLinearColor Pale(0.45f + 0.50f * Main.R / Most, 0.40f + 0.50f * Main.G / Most, 0.36f + 0.50f * Main.B / Most);
	const float Bleached = R.FRandRange(0.20f, 0.48f);
	Look.Main = Main;
	Look.Tip = Mix(Main, Pale, Light < 0.18f ? Bleached * 0.45f : Bleached);  // black hair stays black to the ends
	const float Deep = R.FRandRange(0.30f, 0.46f);
	Look.Mark = FLinearColor(Main.R * Deep, Main.G * Deep * 0.95f, Main.B * Deep * 0.95f);
	if (Light < 0.18f && R.FRand() < 0.55f)
	{
		Look.Mark = Mix(Main, Pale, R.FRandRange(0.40f, 0.70f));  // dark markings would not show
	}
	Look.Gloss = Light < 0.18f ? R.FRandRange(0.5f, 0.95f) : R.FRandRange(0.12f, 0.45f);
}

void HarpyRollPattern(FHarpyLook& Look, int32 Seed)
{
	FRandomStream R(static_cast<int32>(HashCombine(GetTypeHash(Seed), 0x70617474u)));
	Look.Bands = Look.Spots = Look.Fade = Look.Chevrons = Look.Edges = Look.Mottle = Look.Eyes = Look.Shoulder = 0.0f;
	// Out of a hundred: plain, bars, spots, dark ends, pointed bars, pale edges, mottled, eye marks, dark shoulders.
	constexpr int32 Kinds = 9;
	constexpr int32 Harpies[Kinds] = {17, 14, 10, 13, 11, 13, 10, 5, 7};
	constexpr int32 Buzzards[Kinds] = {8, 26, 5, 9, 14, 13, 19, 1, 5};
	int32 Left = R.RandRange(0, 99);
	int32 Kind = 0;
	while (Kind < Kinds - 1 && Left >= (Look.bBirdLegs ? Harpies : Buzzards)[Kind])
	{
		Left -= (Look.bBirdLegs ? Harpies : Buzzards)[Kind++];
	}
	switch (Kind)
	{
	case 1: Look.Bands = static_cast<float>(R.RandRange(3, 9)); break;
	case 2: Look.Spots = static_cast<float>(R.RandRange(6, 11)); break;
	case 3: Look.Fade = R.FRandRange(0.6f, 1.0f); break;
	case 4: Look.Chevrons = static_cast<float>(R.RandRange(4, 9)); break;
	case 5: Look.Edges = R.FRandRange(0.6f, 1.0f); break;
	case 6: Look.Mottle = R.FRandRange(0.5f, 1.0f); break;
	case 7: Look.Eyes = R.FRandRange(0.7f, 1.0f); break;
	case 8: Look.Shoulder = R.FRandRange(0.7f, 1.0f); break;
	default: break;
	}
	if (R.FRand() < 0.35f)
	{
		switch (R.RandRange(0, 3))
		{
		case 0: Look.Fade = FMath::Max(Look.Fade, R.FRandRange(0.2f, 0.5f)); break;
		case 1: Look.Edges = FMath::Max(Look.Edges, R.FRandRange(0.25f, 0.5f)); break;
		case 2: Look.Mottle = FMath::Max(Look.Mottle, R.FRandRange(0.2f, 0.45f)); break;
		default: Look.Shoulder = FMath::Max(Look.Shoulder, R.FRandRange(0.4f, 0.8f)); break;
		}
	}
}

namespace
{
	/** How often feathers go with the hair and not a colouring of their own. */
	constexpr float PawnHarpyLikeHair = 0.72f;

	void PawnHarpyFeathers(FHarpyLook& Look, const FLinearColor& Hair, int32 Seed)
	{
		FRandomStream R(static_cast<int32>(HashCombine(GetTypeHash(Seed), 0x66656174u)));
		if (R.FRand() < PawnHarpyLikeHair)
		{
			HarpyFeathersLikeHair(Look, Hair, Seed);
			HarpyRollPattern(Look, Seed);
		}
		else if (R.FRand() < 0.5f)
		{
			HarpyRollPattern(Look, Seed);  // else the colouring's own markings, as nature has them
		}
	}
}

FHarpyLook HarpyRandomLook(int32 Seed, const FLinearColor& Hair)
{
	FRandomStream R(static_cast<int32>(HashCombine(GetTypeHash(Seed), 0x4a7au)));
	const FPawnHarpyColours& Set = PawnHarpySets[R.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(PawnHarpySets)) - 1)];
	FHarpyLook Look;
	const float Shade = R.FRandRange(0.85f, 1.12f);
	const auto Vary = [&R](const FLinearColor& C, float Times)
	{
		return FLinearColor(FMath::Clamp(C.R * Times * R.FRandRange(0.96f, 1.04f), 0.0f, 1.0f), FMath::Clamp(C.G * Times * R.FRandRange(0.96f, 1.04f), 0.0f, 1.0f),
			FMath::Clamp(C.B * Times * R.FRandRange(0.96f, 1.04f), 0.0f, 1.0f));
	};
	Look.Main = Vary(Set.Main, Shade);
	Look.Tip = Vary(Set.Tip, Shade);
	Look.Mark = Vary(Set.Mark, Shade);
	Look.Scales = Vary(Set.Scales, R.FRandRange(0.85f, 1.15f));
	Look.Talons = Vary(Set.Talons, 1.0f);
	Look.Bands = Set.Bands;
	Look.Spots = Set.Spots;
	Look.Fade = Set.Fade;
	Look.Gloss = Set.Gloss;
	Look.ScaleLine = R.FRandRange(0.50f, 0.75f);
	Look.Shin = R.FRandRange(1.06f, 1.18f);
	Look.Foot = R.FRandRange(-0.4f, 0.4f);
	// Three kinds of foot, as common as each other: flat, raised on the toes, the heel on the back claw.
	const int32 FootKind = R.RandRange(0, 2);
	Look.Ankle = FootKind == 0 ? 0.0f : R.FRandRange(0.7f, 1.0f);
	Look.ClawHeel = FootKind == 2 ? 1.0f : 0.0f;
	Look.Talon = R.FRandRange(-0.4f, 0.6f);
	Look.WingSize = R.FRandRange(0.94f, 1.06f);
	Look.FeatherLength = R.FRandRange(-0.3f, 0.5f);
	Look.FeatherWidth = R.FRandRange(-0.3f, 0.4f);
	Look.Ragged = R.FRandRange(0.12f, 0.35f);
	Look.Ears = R.FRandRange(0.75f, 1.0f);
	PawnHarpyFeathers(Look, Hair, Seed);
	return Look;
}

FHarpyLook ButeosRandomLook(int32 Seed, const FLinearColor& Hair)
{
	FRandomStream R(static_cast<int32>(HashCombine(GetTypeHash(Seed), 0x6275u)));
	const FPawnHarpyColours& Set = PawnButeosSets[R.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(PawnButeosSets)) - 1)];
	FHarpyLook Look = HarpyRandomLook(Seed, Hair);
	Look.Chevrons = Look.Edges = Look.Mottle = Look.Eyes = Look.Shoulder = 0.0f;  // the harpy's; hers are rolled below
	const float Shade = R.FRandRange(0.88f, 1.10f);
	const auto Shaded = [Shade](const FLinearColor& C)
	{
		return FLinearColor(FMath::Min(C.R * Shade, 1.0f), FMath::Min(C.G * Shade, 1.0f), FMath::Min(C.B * Shade, 1.0f));
	};
	Look.Main = Shaded(Set.Main);
	Look.Tip = Shaded(Set.Tip);
	Look.Mark = Shaded(Set.Mark);
	Look.Bands = Set.Bands;
	Look.Spots = Set.Spots;
	Look.Fade = Set.Fade;
	Look.Gloss = Set.Gloss;
	Look.FeatherWidth = R.FRandRange(0.0f, 0.5f);  // broad, a buzzard's
	Look.bBirdLegs = false;
	Look.Shin = 1.0f;
	Look.Ankle = Look.ClawHeel = 0.0f;
	Look.Ears = 0.0f;
	PawnHarpyFeathers(Look, Hair, Seed);
	return Look;
}

FHarpyLook LeatherWingsFor(const FKinLook& Kin, int32 Seed)
{
	FRandomStream R(static_cast<int32>(HashCombine(GetTypeHash(Seed), 0x73657270u)));
	FHarpyLook Look;
	Look.bOn = Look.bLeather = true;
	Look.bBirdLegs = false;
	Look.Shin = 1.0f;
	Look.Ears = 0.0f;
	const float Shade = R.FRandRange(0.90f, 1.08f);
	const auto Mix = [Shade](const FLinearColor& A, const FLinearColor& B, float T)
	{
		return FLinearColor(FMath::Clamp(FMath::Lerp(A.R, B.R, T) * Shade, 0.0f, 1.0f), FMath::Clamp(FMath::Lerp(A.G, B.G, T) * Shade, 0.0f, 1.0f), FMath::Clamp(FMath::Lerp(A.B, B.B, T) * Shade, 0.0f, 1.0f));
	};
	Look.Main = Kin.Base;                       // the scales of arm and fingers go on from the back's
	Look.Tip = Mix(Kin.Base, Kin.Mark, 0.45f);  // the skin between them, darker
	// The sun through it: the scales' own hue, bright, with only a little of the blood in it.
	const float Most = FMath::Max3(Kin.Base.R, Kin.Base.G, FMath::Max(Kin.Base.B, 0.05f));
	const FLinearColor Lit = Mix(FLinearColor(0.80f * Kin.Base.R / Most, 0.80f * Kin.Base.G / Most, 0.80f * Kin.Base.B / Most), Kin.Light, 0.35f);
	Look.Mark = Mix(Lit, FLinearColor(0.78f, 0.40f, 0.16f), 0.22f);
	Look.Gloss = R.FRandRange(0.30f, 0.50f);
	Look.WingSize = R.FRandRange(0.96f, 1.06f);
	return Look;
}

void ASimPawnActor::SetHarpyLine(UMeshComponent* Mesh) const
{
	const USkeletalMeshComponent* Skinned = Cast<USkeletalMeshComponent>(Mesh);
	if (Skinned)
	{
		Mesh->SetCustomPrimitiveDataFloat(HarpyWornLineIndex, Harpy.HasBirdLegs() ? PawnHarpyLineCm(Skinned->GetSkeletalMeshAsset(), Harpy.ScaleLine) : 0.0f);
	}
}

void ASimPawnActor::DestroyHarpy()
{
	for (TObjectPtr<USkeletalMeshComponent>& Leg : HarpyLegs)
	{
		if (Leg)
		{
			Leg->DestroyComponent();
		}
	}
	HarpyLegs.Reset();
	if (HarpyWings)
	{
		HarpyWings->DestroyComponent();
		HarpyWings = nullptr;
	}
	bRestWings = false;
}

void ASimPawnActor::SetHarpy(const FHarpyLook& Look)
{
	const USkeletalMesh* BodyMesh = MakeHumanMesh ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr;
	if (!BodyMesh)
	{
		return;
	}
	if (Harpy == Look && HarpyBody.Get() == BodyMesh)
	{
		SeatHarpyWings();  // the pawn's own sliders may have moved its back
		return;
	}
	const bool bRemake = Look.bOn != Harpy.bOn || Look.bBirdLegs != Harpy.bBirdLegs || Look.bLeather != Harpy.bLeather || HarpyBody.Get() != BodyMesh;
	Harpy = Look;
	HarpyBody = BodyMesh;
	if (bRemake)
	{
		DestroyHarpy();
	}
	if (Harpy.bOn && bRemake)
	{
		USimPawnSubsystem* Pawns = GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
		UMaterialInterface* Scale = PawnHarpyAsset<UMaterialInterface>(HarpyScaleName);
		UMaterialInterface* Talon = PawnHarpyAsset<UMaterialInterface>(HarpyTalonName);
		const auto Hang = [this](USkeletalMesh* Mesh)
		{
			USkeletalMeshComponent* Component = NewObject<USkeletalMeshComponent>(this);
			Component->SetSkeletalMeshAsset(Mesh);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			Component->bReceivesDecals = false;
			return Component;
		};
		for (const TCHAR* Side : {TEXT("L"), TEXT("R")})
		{
			if (!Harpy.bBirdLegs)
			{
				break;  // the person's own legs and feet
			}
			USkeletalMesh* Mesh = Pawns && !Looks.MakeHuman.IsEmpty() ? Pawns->GetGarmentMesh(Looks.MakeHuman, FString(HarpyLegGarment) + Side) : nullptr;
			if (!Mesh || !Scale || !Talon)
			{
				UE_LOG(LogTemp, Warning, TEXT("Harpy: %s has no leg %s (the makehuman-garments and harpy-art steps)"), *GetName(), Side);
				continue;
			}
			USkeletalMeshComponent* Leg = Hang(Mesh);
			Leg->SetupAttachment(MakeHumanMesh);
			Leg->RegisterComponent();
			Leg->SetLeaderPoseComponent(MakeHumanMesh);
			const TArray<FName> Slots = Leg->GetMaterialSlotNames();
			for (int32 I = 0; I < Slots.Num(); ++I)
			{
				Leg->SetMaterial(I, Slots[I].ToString().Contains(TEXT("Talon")) ? Talon : Scale);
			}
			HarpyLegs.Add(Leg);
		}
		if (USkeletalMesh* Mesh = PawnHarpyAsset<USkeletalMesh>(Harpy.bLeather ? LeatherWingsName : HarpyWingsName))
		{
			HarpyWings = Hang(Mesh);
			HarpyWings->SetupAttachment(MakeHumanMesh, HarpyWingBone);
			// Posed by hand (PoseHarpyWings): folded, nothing is worked out until the pawn sits, stands or flies.
			HarpyWings->PrimaryComponentTick.bStartWithTickEnabled = false;
			HarpyWings->RegisterComponent();
			HarpyWings->SetAnimInstanceClass(UHarpyWingAnimInstance::StaticClass());
		}
	}
	// Where the scales start: the skin below it goes, and so does everything worn.
	MakeHumanMesh->SetCustomPrimitiveDataFloat(HarpyBodyLineIndex, Harpy.HasBirdLegs() ? PawnHarpyLineCm(BodyMesh, Harpy.ScaleLine) : 0.0f);
	MakeHumanMesh->SetCustomPrimitiveDataVector3(HarpyBodyColourIndex, PawnHarpyLinear(Harpy.Scales));
	for (UMeshComponent* Worn : WornMeshes)
	{
		if (Worn)
		{
			SetHarpyLine(Worn);
		}
	}
	// The leg's own sliders are morphs the body doesn't have: set on the body, whatever follows its shape copies them.
	const auto Both = [](USkeletalMeshComponent* Mesh, const TCHAR* More, const TCHAR* Less, float Value)
	{
		Mesh->SetMorphTarget(More, FMath::Max(Value, 0.0f), false);
		Mesh->SetMorphTarget(Less, FMath::Max(-Value, 0.0f), false);
	};
	Both(MakeHumanMesh, TEXT("HarpyTalonLong"), TEXT("HarpyTalonShort"), Harpy.HasBirdLegs() ? Harpy.Talon : 0.0f);
	Both(MakeHumanMesh, TEXT("HarpyFootBig"), TEXT("HarpyFootSmall"), Harpy.HasBirdLegs() ? Harpy.Foot : 0.0f);
	MakeHumanMesh->SetMorphTarget(TEXT("HarpyAnkleRaised"), Harpy.HasBirdLegs() ? Harpy.Ankle * (1.0f - Harpy.ClawHeel) : 0.0f, false);
	MakeHumanMesh->SetMorphTarget(TEXT("HarpyClawHeel"), Harpy.HasBirdLegs() ? Harpy.Ankle * Harpy.ClawHeel : 0.0f, false);
	// The height that goes with it at once: a portrait's double has no sim to bring it along (UpdateSuitBody).
	SuitBody.sole = Harpy.HasBirdLegs() ? 0.01f * Harpy.HeelCm() : (bSuitDrawn ? SuitTarget.sole : 0.0f);
	if (UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()))
	{
		Anim->SetSuitBody(SuitBody);
		Anim->SetHarpyFeet(Harpy.HasBirdLegs(), Harpy.ForwardCm(), Harpy.BehindCm());
	}
	for (USkeletalMeshComponent* Leg : HarpyLegs)
	{
		SetHarpyLine(Leg);
		Leg->SetCustomPrimitiveDataVector3(HarpyLegScaleIndex, PawnHarpyLinear(Harpy.Scales));
		Leg->SetCustomPrimitiveDataVector3(HarpyLegTalonIndex, PawnHarpyLinear(Harpy.Talons));
	}
	if (HarpyWings)
	{
		Both(HarpyWings, TEXT("HarpyFeathersLong"), TEXT("HarpyFeathersShort"), Harpy.FeatherLength);
		Both(HarpyWings, TEXT("HarpyFeathersFull"), TEXT("HarpyFeathersSlim"), Harpy.FeatherWidth);
		HarpyWings->SetCustomPrimitiveDataVector3(HarpyWingMainIndex, PawnHarpyLinear(Harpy.Main));
		HarpyWings->SetCustomPrimitiveDataVector3(HarpyWingTipIndex, PawnHarpyLinear(Harpy.Tip));
		HarpyWings->SetCustomPrimitiveDataVector3(HarpyWingMarkIndex, PawnHarpyLinear(Harpy.Mark));
		HarpyWings->SetCustomPrimitiveDataFloat(HarpyWingBandsIndex, FMath::RoundToFloat(Harpy.Bands));
		HarpyWings->SetCustomPrimitiveDataFloat(HarpyWingSpotsIndex, FMath::RoundToFloat(Harpy.Spots));
		HarpyWings->SetCustomPrimitiveDataFloat(HarpyWingFadeIndex, Harpy.Fade);
		HarpyWings->SetCustomPrimitiveDataFloat(HarpyWingGlossIndex, Harpy.Gloss);
		HarpyWings->SetCustomPrimitiveDataFloat(HarpyWingRaggedIndex, Harpy.Ragged);
		const float More[HarpyWingMoreCount] = {FMath::RoundToFloat(Harpy.Chevrons), Harpy.Edges, Harpy.Mottle, Harpy.Eyes, Harpy.Shoulder};
		for (int32 I = 0; I < HarpyWingMoreCount; ++I)
		{
			HarpyWings->SetCustomPrimitiveDataFloat(HarpyWingMoreIndex + I, More[I]);
		}
	}
	GarmentMorphHash = 0;  // the new legs take the body's build
	SyncGarmentMorphs();
	for (USkeletalMeshComponent* Leg : HarpyLegs)
	{
		for (int32 Toe = 0; Toe < colony::kPoseToes; ++Toe)
		{
			PawnHarpySetToe(*Leg, Toe, Harpy.Toes);
		}
	}
	SeatHarpyWings();
	PoseHarpyWings();
}

void ASimPawnActor::PoseHarpyWings()
{
	UHarpyWingAnimInstance* Anim = HarpyWings ? Cast<UHarpyWingAnimInstance>(HarpyWings->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		return;
	}
	const colony::WingKind Kind = Harpy.bLeather ? colony::WingKind::Leather : colony::WingKind::Feather;
	Anim->Kind = Kind;
	WingsAtRest.setKind(Kind);
	if (FlightWeight > 0.0f)
	{
		Anim->Wings[0] = FlightPose.wing[0];
		Anim->Wings[1] = FlightPose.wing[1];
		WingsAtRest.over(Anim->Wings[0]);  // off before they were quite out
		WingsAtRest.over(Anim->Wings[1]);
	}
	else
	{
		WingsAtRest.pose(Anim->Wings[0]);
		Anim->Wings[1] = Anim->Wings[0];
	}
	if (WingsLimp.on())
	{
		std::array<colony::WingPose, 2> Both{Anim->Wings[0], Anim->Wings[1]};
		WingsLimp.over(Both);
		Anim->Wings[0] = Both[0];
		Anim->Wings[1] = Both[1];
	}
	Anim->bLost[0] = (SeveredShown & colony::kSeveredLeftWing) != 0 && !bWingWhole;
	Anim->bLost[1] = (SeveredShown & colony::kSeveredRightWing) != 0 && !bWingWhole;
	HarpyWings->TickAnimation(0.0f, false);
	HarpyWings->RefreshBoneTransforms();
	HarpyWings->MarkRenderDynamicDataDirty();
}

bool ASimPawnActor::UpdateLimpWings(const colony::ThingView& Now, float DeltaTime)
{
	UHarpyWingAnimInstance* Anim = HarpyWings ? Cast<UHarpyWingAnimInstance>(HarpyWings->GetAnimInstance()) : nullptr;
	const USkeletalMesh* BodyMesh = MakeHumanMesh ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr;
	const int32 Bone = BodyMesh ? BodyMesh->GetRefSkeleton().FindBoneIndex(HarpyWingBone) : INDEX_NONE;
	// Someone comes down on its back, or it is thrown on it: the wings give way to both sides (docs/design/executions.md).
	const bool bGiveWay = Now.executedBy != colony::kNoEntity && IsInMotionClip();
	const bool bLimp = bRagdoll || bGiveWay || ((Now.dead || Now.downed) && !Now.crawling && Now.posture != colony::PawnPosture::Lie);
	if (!Anim || Bone == INDEX_NONE || !bLimp || Now.carriedBy != colony::kNoEntity)
	{
		WingsLimp.leave();
		return WingsLimp.step(colony::WingLimp::Body(), DeltaTime);
	}
	// The map in the body frame's hand: y the other way round, as PawnFlightNode.cpp has it for the bones.
	const auto At = [](const FVector& V) { return colony::PoseVec{static_cast<float>(V.X * 0.01), static_cast<float>(V.Y * -0.01), static_cast<float>(V.Z * 0.01)}; };
	const FQuat Rest = FAnimationRuntime::GetComponentSpaceTransformRefPose(BodyMesh->GetRefSkeleton(), Bone).GetRotation();
	const FQuat Back = (MakeHumanMesh->GetSocketTransform(HarpyWingBone).GetRotation() * Rest.Inverse()).GetNormalized();
	const FVector Floor = bRagdoll ? RagdollGround : GetActorLocation();
	const FVector Up = bRagdoll ? RagdollGroundNormal : FVector::UpVector;
	// From the map's corner nearby, so that no centimetre gets lost far out.
	const FVector Near(FMath::GridSnap(Floor.X, 100000.0), FMath::GridSnap(Floor.Y, 100000.0), 0.0);
	colony::WingLimp::Body Limp;
	Limp.back = colony::PoseTurn{static_cast<float>(-Back.X), static_cast<float>(Back.Y), static_cast<float>(-Back.Z), static_cast<float>(Back.W)};
	Limp.root = {At(HarpyWings->GetSocketLocation(TEXT("wing_01_l")) - Near), At(HarpyWings->GetSocketLocation(TEXT("wing_01_r")) - Near)};
	Limp.ground = At(Floor - Near);
	Limp.up = colony::PoseVec{static_cast<float>(Up.X), static_cast<float>(-Up.Y), static_cast<float>(Up.Z)};
	Limp.size = static_cast<float>(HarpyWings->GetComponentScale().Z);
	if (!WingsLimp.on())
	{
		WingsLimp.start(Limp, {Anim->Wings[0], Anim->Wings[1]}, Harpy.bLeather ? colony::WingKind::Leather : colony::WingKind::Feather);
	}
	return WingsLimp.step(Limp, DeltaTime);
}

void ASimPawnActor::SetWingsHurt(float Left, float Right)
{
	const USkeletalMesh* Mesh = HarpyWings ? HarpyWings->GetSkeletalMeshAsset() : nullptr;
	const int32 Bone = Mesh ? Mesh->GetRefSkeleton().FindBoneIndex(TEXT("wing_02_l")) : INDEX_NONE;
	if (Bone == INDEX_NONE)
	{
		return;
	}
	const bool bLeftUp = FAnimationRuntime::GetComponentSpaceTransformRefPose(Mesh->GetRefSkeleton(), Bone).GetLocation().X > 0.0;
	const float Up = bLeftUp ? Left : Right;
	const float Down = bLeftUp ? Right : Left;
	const TArray<float>& Now = HarpyWings->GetCustomPrimitiveData().Data;
	const auto Was = [&Now](int32 Index) { return Now.IsValidIndex(Index) ? Now[Index] : 0.0f; };
	if (FMath::IsNearlyEqual(Was(HarpyWingHurtIndex), Up, 0.004f) && FMath::IsNearlyEqual(Was(HarpyWingHurtIndex + 1), Down, 0.004f))
	{
		return;
	}
	HarpyWings->SetCustomPrimitiveDataFloat(HarpyWingHurtIndex, Up);
	HarpyWings->SetCustomPrimitiveDataFloat(HarpyWingHurtIndex + 1, Down);
	HarpyWings->SetCustomPrimitiveDataFloat(HarpyWingHurtSeedIndex, static_cast<float>(static_cast<uint32>(entt::to_integral(Thing)) % 97u) + 1.0f);
}

void ASimPawnActor::SeatHarpyWings()
{
	const USkeletalMesh* BodyMesh = MakeHumanMesh ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr;
	USkeletalMesh* WingMesh = HarpyWings ? HarpyWings->GetSkeletalMeshAsset() : nullptr;
	const UHarpyWingSeats* Seats = WingMesh ? WingMesh->GetAssetUserData<UHarpyWingSeats>() : nullptr;
	const int32 Bone = BodyMesh ? BodyMesh->GetRefSkeleton().FindBoneIndex(HarpyWingBone) : INDEX_NONE;
	const FHarpyWingSeat* Seat = Seats && BodyMesh ? Seats->Seats.FindByPredicate([BodyMesh](const FHarpyWingSeat& S) { return S.Body == BodyMesh->GetFName(); }) : nullptr;
	if (!Seat || Bone == INDEX_NONE)
	{
		return;
	}
	// The back moves with the pawn's build, age and weight; the wings go with the skin there.
	FVector Back = Seat->Root;
	const TMap<FName, float>& Curves = MakeHumanMesh->GetMorphTargetCurves();
	for (int32 I = 0; I < Seat->Sliders.Num() && I < Seat->Moves.Num(); ++I)
	{
		if (const float* Value = Curves.Find(Seat->Sliders[I]))
		{
			Back += Seat->Moves[I] * *Value;
		}
	}
	const FTransform InBody(FQuat::Identity, Back, FVector(Harpy.WingSize));
	HarpyWings->SetRelativeTransform(InBody.GetRelativeTransform(FAnimationRuntime::GetComponentSpaceTransformRefPose(BodyMesh->GetRefSkeleton(), Bone)));
}

bool ASimPawnActor::GetTalonHold(FVector& OutMiddle, FVector& OutAcross) const
{
	if (!Harpy.HasBirdLegs() || !MakeHumanMesh)
	{
		return false;
	}
	const FVector Left = MakeHumanMesh->GetSocketLocation(TEXT("foot_l"));
	const FVector Right = MakeHumanMesh->GetSocketLocation(TEXT("foot_r"));
	OutMiddle = 0.5 * (Left + Right);
	OutAcross = (Right - Left).GetSafeNormal(UE_SMALL_NUMBER, GetActorRightVector());
	return true;
}

float ASimPawnActor::GetFlightAim(FQuat& OutFrame) const
{
	if (FlightBody <= 0.0f || FlightLast.aim <= 0.0f)
	{
		return 0.0f;
	}
	const auto InWorld = [this](const colony::PoseVec& V)
	{
		return GetActorRotation().RotateVector(FVector(-V.y, -V.x, V.z));  // the pose: x to its left, y behind it
	};
	OutFrame = FRotationMatrix::MakeFromXZ(InWorld(FlightPose.aimWay), InWorld(FlightPose.aimUp)).ToQuat();
	return FlightLast.aim * FMath::SmoothStep(0.0f, 1.0f, FlightBody);
}

colony::HoldBody ASimPawnActor::GetHoldBody() const
{
	colony::HoldBody Out;
	const USkeletalMeshComponent* Mesh = MakeHumanMesh ? MakeHumanMesh.Get() : Body.Get();
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	const int32 Pelvis = Asset ? Asset->GetRefSkeleton().FindBoneIndex(TEXT("pelvis")) : INDEX_NONE;
	const double RigHips = 100.0 * static_cast<double>(colony::FlightPoser::jointAtRest(0).z);
	const double Hips = Pelvis != INDEX_NONE ? FAnimationRuntime::GetComponentSpaceTransformRefPose(Asset->GetRefSkeleton(), Pelvis).GetLocation().Z : RigHips;
	Out.size = GetBodyScale() * static_cast<float>(FMath::Clamp(Hips / FMath::Max(1.0, RigHips), 0.5, 2.0));
	// -1 thin, 1 heavy, 3 giant and obese; what is worn over it adds a little.
	Out.girth = FMath::Clamp(1.0f + 0.2f * GetBodyGirth(), 0.8f, 1.6f);
	return Out;
}

bool ASimPawnActor::UpdateFlight(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, bool bAtOnce, float DeltaTime)
{
	const int32 Style = GPawnSoftFlight.GetValueOnGameThread();
	const bool bFluid = Style >= 2;
	// On its feet too while it takes somebody up into its arms or lays them down (docs/design/flight.md "In its arms").
	const bool bGathers = bFluid && !Now.flying.on && Now.flying.arms && Now.flying.prey != colony::kNoEntity && !Now.downed;
	// And whoever takes somebody up in both arms on foot, wings or none: kneel, ease them flat, stand up with them, and the other
	// way round (docs/design/pawn-carry.md). In between it walks as ever, only its arms hold them (BodyCarryArms.cpp).
	const UBodyCarrySubsystem* BodyCarry = GetWorld()->GetSubsystem<UBodyCarrySubsystem>();
	const bool bLifts = bFluid && !Now.flying.on && !bGathers && (Now.carryFront || Harpy.bOn) && Now.carryingPawn != colony::kNoEntity && MakeHumanMesh &&
						(Now.carryPhase == 1 || Now.carryPhase == 3) && !Now.downed;
	const colony::Entity InArms = bLifts ? Now.carryingPawn : Now.flying.prey;
	float ShownHeld = 0.0f;
	const colony::HoldFrom* Lay = BodyCarry && (bLifts || Now.flying.arms) && InArms != colony::kNoEntity ? BodyCarry->FindArms(entt::to_integral(InArms), ShownHeld) : nullptr;
	const bool bFlies = (Now.flying.on || bGathers || bLifts) && !bRagdoll && !Now.dead;
	if (!bFlies && FlightWeight <= 0.0f)
	{
		return false;
	}
	const float Target = bFlies ? 1.0f : 0.0f;
	// The fluid flight comes down with a landing of its own, which has the body until it is over or the pawn does something else.
	const bool bUp = !bRagdoll && !Now.dead && !Now.downed && Now.posture == colony::PawnPosture::Stand;
	const bool bSettles = bFluid && !bFlies && bUp && Now.carryingPawn == colony::kNoEntity && FlightFlow.started() && FlightFlow.landed() < PawnFluidStandSeconds && FMath::Square(Now.vx) + FMath::Square(Now.vy) < FMath::Square(PawnFluidStill / static_cast<float>(PawnFlightStepsPerSecond));
	if (!bSettles || bAtOnce)
	{
		FlightBody = bAtOnce ? Target : FMath::FInterpConstantTo(FlightBody, Target, DeltaTime, 1.0f / (bFlies ? (bFluid ? PawnFluidInSeconds : PawnFlightInSeconds) : PawnFlightOutSeconds));
	}
	FlightWeight = bAtOnce || bFlies ? Target : FMath::FInterpConstantTo(FlightWeight, Target, DeltaTime, 1.0f / (bFluid ? PawnFluidFoldSeconds : PawnFlightFoldSeconds));
	// By the sim's own time, so the wings keep still while the game is paused and beat faster when it runs faster.
	const double Clock = (static_cast<double>(Bridge.GetSteps()) + Bridge.GetBlendAlpha()) / PawnFlightStepsPerSecond;
	const float Since = FlightClock < 0.0 ? 0.0f : static_cast<float>(FMath::Clamp(Clock - FlightClock, 0.0, PawnFlightLongestLook));
	const colony::FlightPoser* Poser = PawnFlightPoser(Bridge.GetDefs());
	UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	// The ground her feet reach for, where and which way she is drawn.
	const auto Ground = [this, &Bridge, &Now](colony::FlightPoseIn& In)
	{
		if (In.lift < PawnFluidGroundLift && Bridge.GetSim())
		{
			const FVector Here = (GetActorLocation() - Bridge.GetWorldOrigin()) / 100.0;
			const FVector Ahead = GetActorForwardVector();
			colony::flightPoseGround(Bridge.GetSim()->map(), static_cast<float>(Here.X), static_cast<float>(Here.Y), Now.level, static_cast<float>(FMath::Atan2(Ahead.Y, Ahead.X)), In);
		}
	};
	if (bFlies && Poser)
	{
		colony::FlightPoseIn In = Before ? colony::flightPoseBetween(*Before, Now, Bridge.GetBlendAlpha()) : colony::flightPoseIn(Now);
		if (bLifts)
		{
			In = colony::FlightPoseIn();
			In.phase = colony::FlightPhase::Ground;
			In.seconds = PawnLiftStoodSeconds;
			In.lift = In.spread = 0.0f;
			In.pitch = PawnLiftPitch;
			In.holds = 0.001f;
		}
		if (Lay && In.holds > 0.0f)
		{
			// Exactly as far as the one in its arms is shown, and round how they lie.
			In.holds = FMath::Max(0.001f, ShownHeld);
			In.from = Lay;
		}
		FlightCarries = bAtOnce ? In.carries : FMath::FInterpTo(FlightCarries, In.carries, DeltaTime, PawnFlightCarrySpeed);
		In.carries = FlightCarries;
		In.armed = Now.weapon.valid() ? 1.0f : 0.0f;
		In.legs = Anim ? Anim->LegLength * 0.5f * (1.0f + Anim->ShinLength) : 1.0f;
		In.shin = Anim ? Anim->ShinLength : 1.0f;
		In.heel = Harpy.bOn ? 0.01f * Harpy.HeelCm() : 0.0f;
		In.ahead = Harpy.bOn ? 0.01f * Harpy.ForwardCm() : 0.0f;
		In.toes = Harpy.HasBirdLegs() ? Harpy.Toes : 0.0f;
		In.human = bLifts ? !Harpy.HasBirdLegs() : Harpy.bOn && !Harpy.bBirdLegs;
		In.wings = Harpy.bLeather ? colony::WingKind::Leather : colony::WingKind::Feather;
		In.tail = Anim && Anim->GetTailBones() > 0 ? 1.0f : 0.0f;
		In.spread = bGathers || bLifts ? 0.0f : In.spread;
		if (In.holds > 0.0f)
		{
			// Arms round them as wide as the two bodies are.
			const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
			const ASimPawnActor* Prey = Pawns ? Pawns->FindPawn(InArms) : nullptr;
			In.self = GetHoldBody();
			In.held = Prey ? Prey->GetHoldBody() : colony::HoldBody{};
		}
		FlightBeat = FlightClock < 0.0 ? In.beat : colony::softBeat(FlightBeat, In.flap, Since);
		FlightClock = Clock;
		if (bFluid)
		{
			if (!FlightFlow.started())
			{
				FlightFlow.start(static_cast<uint32>(Now.id));
			}
			Ground(In);
			FlightFlow.follow(In, Since);
		}
		else if (Style != 0)
		{
			In.soft = true;
			In.beat = FlightBeat;
			In.time = static_cast<float>(FMath::Fmod(Clock, 3600.0));
		}
		FlightLast = In;
		Poser->pose(In, FlightPose);
		if (bFluid)
		{
			FlightFlow.settle(In, FlightPose, Since);
		}
		FlightLast.from = nullptr;  // gone by the next frame
	}
	else if (Poser && bFluid && FlightFlow.started() && FlightWeight > 0.0f)
	{
		// Down again: the knees take the weight, the wings close and the pawn stands up.
		FlightClock = Clock;
		colony::FlightPoseIn In;
		In.phase = colony::FlightPhase::Ground;
		// The actor itself is still on its way down during the step it lands in.
		In.lift = Before && Before->flying.on ? Before->flying.lift * (1.0f - Bridge.GetBlendAlpha()) : 0.0f;
		In.spread = 0.0f;
		In.armed = FlightLast.armed;
		In.legs = FlightLast.legs;
		In.shin = FlightLast.shin;
		In.heel = FlightLast.heel;
		In.ahead = FlightLast.ahead;
		In.toes = FlightLast.toes;
		In.human = FlightLast.human;
		In.wings = FlightLast.wings;
		In.tail = FlightLast.tail;
		Ground(In);
		FlightFlow.follow(In, Since);
		Poser->pose(In, FlightPose);
		FlightFlow.settle(In, FlightPose, Since);
		FlightLast = In;
	}
	else if (Poser)
	{
		// Down again: the wings close from however wide they last were.
		FlightClock = -1.0;
		colony::FlightPoseIn In = FlightLast;
		In.spread *= FMath::SmoothStep(0.0f, 1.0f, FlightWeight);
		In.flap *= FlightWeight;
		Poser->pose(In, FlightPose);
	}
	if (FlightWeight <= 0.0f || !bFluid)
	{
		FlightFlow.start(static_cast<uint32>(Now.id));
	}
	if (Anim)
	{
		if (Anim->GetTailBones() > 0)
		{
			if (FlightBody <= 0.0f)
			{
				FlightTail.start();
			}
			else if (Poser)
			{
				FlightTail.step(FlightLast, FlightPose, Anim->GetTailBones(), Since);
			}
			Anim->SetTailFlight(FMath::SmoothStep(0.0f, 1.0f, FlightBody), FlightTail);
		}
		Anim->SetFlight(FMath::SmoothStep(0.0f, 1.0f, FlightBody), FlightPose, FlightLast.aim);
	}
	if (HarpyWings)
	{
		PoseHarpyWings();
	}
	return bFlies;
}

void ASimPawnActor::UpdateHarpy(const colony::ThingView& Now, bool bSeated, bool bFlies, float DeltaTime)
{
	if (!Harpy.bOn)
	{
		return;
	}
	SetWingsHurt(0.01f * Now.wingHurt[0], 0.01f * Now.wingHurt[1]);
	// An artificial leg replaces the bird's as it does anyone's.
	for (int32 Side = 0; Side < HarpyLegs.Num(); ++Side)
	{
		const bool bShow = Now.limbTiers[colony::kLimbLeftLeg + Side] == 0;
		if (HarpyLegs[Side] && HarpyLegs[Side]->IsVisible() != bShow)
		{
			HarpyLegs[Side]->SetVisibility(bShow);
		}
	}
	const bool bTight = bSeated || bRagdoll || Now.downed || Now.dead || Now.posture == colony::PawnPosture::Lie;
	// The toes close as a foot comes off the ground and open as it lands, whatever clip moves the leg.
	const USkeletalMesh* BodyMesh = MakeHumanMesh ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr;
	for (int32 Side = 0; BodyMesh && Side < HarpyLegs.Num(); ++Side)
	{
		if (!HarpyLegs[Side] || !HarpyLegs[Side]->IsVisible())
		{
			continue;
		}
		const FName Foot = Side == 0 ? TEXT("foot_l") : TEXT("foot_r");
		const int32 Bone = BodyMesh->GetRefSkeleton().FindBoneIndex(Foot);
		float Target = PawnHarpySlackToes;
		// The fluid flight has the toes for as long as it has the feet, each by itself and already eased.
		const float Flies = FlightFlow.started() ? FMath::SmoothStep(0.0f, 1.0f, FlightBody) : bFlies ? 1.0f : 0.0f;
		if (!bTight && Bone != INDEX_NONE)
		{
			const double Rest = FAnimationRuntime::GetComponentSpaceTransformRefPose(BodyMesh->GetRefSkeleton(), Bone).GetLocation().Z;
			const double Lift = MakeHumanMesh->GetSocketTransform(Foot, RTS_Component).GetLocation().Z - Rest - Harpy.HeelCm();
			Target = FMath::Lerp(Harpy.Toes, FMath::Max(PawnHarpyLiftedToes, Harpy.Toes), FMath::Clamp(static_cast<float>(Lift) / PawnHarpyLiftCm, 0.0f, 1.0f));
		}
		for (int32 Toe = 0; Toe < colony::kPoseToes; ++Toe)
		{
			const float Shut = PawnHarpyToe(*HarpyLegs[Side], Toe);
			const float Goal = Flies > 0.0f ? FMath::Lerp(Target, FlightPose.toe[Side][Toe], Flies) : Target;
			if (FMath::Abs(Shut - Goal) > 0.01f)
			{
				PawnHarpySetToe(*HarpyLegs[Side], Toe, FlightFlow.started() && Flies >= 1.0f ? Goal : FMath::FInterpTo(Shut, Goal, DeltaTime, PawnHarpyToeSpeed));
			}
		}
	}
}
