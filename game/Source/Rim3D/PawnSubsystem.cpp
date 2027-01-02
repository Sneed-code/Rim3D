#include "PawnSubsystem.h"

#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"
#include "DrawDebugHelpers.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/PackageName.h"
#include "PoseSearch/PoseSearchDatabase.h"

#include "AnimalSubsystem.h"
#include "BuildingSubsystem.h"
#include "FrameCost.h"
#include "ColonyHudSubsystem.h"
#include "CrashIntroSubsystem.h"
#include "CrowdTiming.h"
#include "HarpyArt.h"
#include "KinArt.h"
#include "RaceArt.h"
#include "LevelsSubsystem.h"
#include "PawnActor.h"
#include "PawnFaces.h"
#include "CreatorPeople.h"
#include "MakeHumanArt.h"
#include "Retargeter/IKRetargeter.h"
#include "PawnLooks.h"
#include "SimSubsystem.h"
#include "SlowTime.h"
#include "VisualMesh.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/OutfitLook.h"
#include "ColonySim/Snapshot.h"

DEFINE_LOG_CATEGORY_STATIC(LogSimPawns, Log, All);
CSV_DEFINE_CATEGORY(RimCrowd, true);

namespace
{
	TAutoConsoleVariable<int32> GPawnsFullDetail(
		TEXT("Pawns.FullDetail"), 20, TEXT("How many pawns nearest the camera get full motion matching."), ECVF_Default);
	TAutoConsoleVariable<float> GPawnsNearDistance(
		TEXT("Pawns.NearDistance"), 40.0f, TEXT("Metres: past this, pawns update their animation 8 times a second instead of 20."), ECVF_Default);
	TAutoConsoleVariable<int32> GPawnsRandomPeople(
		TEXT("Pawns.RandomPeople"), 1,
		TEXT("1 draws every person without a creator look (raiders, traders, wanderers) as the creator's random person from their looks, ")
		TEXT("so clothes, armour and bare skin show; 0 leaves them as plain mannequins."), ECVF_Default);
	TAutoConsoleVariable<int32> GPawnsMetaHumans(
		TEXT("Pawns.MetaHumans"), 0, TEXT("1 draws pawns as MetaHumans (driven by a hidden mannequin), 0 as mannequins."), ECVF_Default);
	TAutoConsoleVariable<float> GPawnsSkinRoughness(
		TEXT("Look.SkinRoughness"), -1.0f, TEXT("Skin roughness for every pawn (lower is shinier); negative uses data/look.json \"skin\"."), ECVF_Default);
	TAutoConsoleVariable<float> GPawnsSkinSpecular(
		TEXT("Look.SkinSpecular"), -1.0f, TEXT("Skin specular for every pawn (0.5 is the engine's default); negative uses data/look.json \"skin\"."), ECVF_Default);
	TAutoConsoleVariable<int32> GPawnsShowDetail(
		TEXT("Pawns.ShowDetail"), 0, TEXT("1 marks each pawn's animation detail over its head: green full, yellow near, red far."), ECVF_Default);

	TAutoConsoleVariable<int32> GPawnsCrowdSavings(
		TEXT("Pawns.CrowdSavings"), 1,
		TEXT("1 keeps what a pawn's drawing worked out (looks, clothes' shapes, weapon grips, unseen faces) until it changes, 0 works it out ")
		TEXT("every frame. Looks the same; for measuring (docs/design/crowd-fps.md)."), ECVF_Default);
	TAutoConsoleVariable<int32> GPawnsFarBodies(
		TEXT("Pawns.FarBodiesSlow"), 0,
		TEXT("1 poses the bodies of pawns past Pawns.NearDistance 8 times a second, like the hidden animation they copy; 0 every frame."), ECVF_Default);

	TAutoConsoleVariable<int32> GPawnsBigCrowd(
		TEXT("Pawns.BigCrowd"), 100,
		TEXT("With this many people or more, those past Pawns.NearDistance are posed 8 times a second (flyers in the air every frame) and ")
		TEXT("left out of ray tracing; 0 never (docs/design/crowd-fps.md)."), ECVF_Default);

	constexpr float PawnNearTickInterval = 1.0f / 20.0f;
	constexpr float PawnFarTickInterval = 1.0f / 8.0f;

	const TCHAR* const PawnBodyMeshPath = TEXT("/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin");
	const TCHAR* const PawnMetaHumanClassPath = TEXT("/Game/MetaHumans/Kellan/BP_Kellan.BP_Kellan_C");
	// Standing still: calm Mixamo standing idles with the feet planted, retargeted onto the mannequin by the MakeHumanArt
	// commandlet (docs/design/pawns.md "Standing still"). Each was measured from its FBX (2026-11-18): neither foot moves
	// more than 0.3 cm over the clip. Clips with the same Feet number stand on the same footprint (to the millimetre); a
	// pawn drifts between any of them while it stands (its feet are held where they stand, the legs bend). Left
	// out on purpose: Action Adventure "idle (2)" (one foot well forward), "idle (3)" (steps with the right foot), the
	// fighting crouches and the bow and magic idles with raised arms. The sample's own idles shuffled a foot.
	struct FPawnStandIdle
	{
		const TCHAR* Path;
		int32 Feet;
	};
	const FPawnStandIdle PawnStandIdles[] = {
		{TEXT("/Game/Rim3D/Generated/Animations/Mixamo/MeleeAxe/A_ProMeleeAxeUnarmedIdle.A_ProMeleeAxeUnarmedIdle"), 0},
		{TEXT("/Game/Rim3D/Generated/Animations/Mixamo/MeleeAxe/A_ProMeleeAxeUnarmedIdleLookingVer1.A_ProMeleeAxeUnarmedIdleLookingVer1"), 0},
		{TEXT("/Game/Rim3D/Generated/Animations/Mixamo/MeleeAxe/A_ProMeleeAxeUnarmedIdleLookingVer2.A_ProMeleeAxeUnarmedIdleLookingVer2"), 0},
		{TEXT("/Game/Rim3D/Generated/Animations/Mixamo/Longbow/A_ProLongbowUnarmedIdle01.A_ProLongbowUnarmedIdle01"), 1},
	};
	const TCHAR* const PawnIdlePath = TEXT("/Game/Characters/UEFN_Mannequin/Animations/Idle/M_Neutral_Stand_Idle_Loop.M_Neutral_Stand_Idle_Loop");
	const TCHAR* const PawnWalkPath = TEXT("/Game/Characters/UEFN_Mannequin/Animations/Walk/M_Neutral_Walk_Loop_F.M_Neutral_Walk_Loop_F");
	const TCHAR* const PawnRunPath = TEXT("/Game/Characters/UEFN_Mannequin/Animations/Run/M_Neutral_Run_Loop_F.M_Neutral_Run_Loop_F");
	// Placeholder for picking up and putting down until there are real action animations: a short crouch.
	const TCHAR* const PawnCrouchPath = TEXT("/Game/Characters/UEFN_Mannequin/Animations/Idle/M_Neutral_Crouch_Idle_Loop.M_Neutral_Crouch_Idle_Loop");

	// The sample's standing locomotion databases (its crouch, jump and traversal ones are left out). The sprint ones only
	// match the player's body sprinting (Shift): every other pawn moves at its cruise speed or slower.
	// Not the sample's idle or turn-in-place databases: their clips shift the weight, step a foot forward and shuffle, and
	// motion matching reached for them whenever a pawn was nearly still (turning to face, between swings, just stopped),
	// so the shuffle kept coming back after the standing idle was added (sneed, 2026-11-17 and 2026-11-18). A standing
	// pawn plays the standing idles above. Nor the starts and pivots: their "reface" clips turn the body round by their
	// own root, which is dropped here (the actor's yaw follows the sim), so a pawn setting off or turning back spun its
	// legs and feet round under it (the `idle` smoke test, 2026-11-19: feet jumping 10 cm a frame). Setting off now
	// blends from the standing idle straight into the walk, run or sprint loop, and a turn is the loop turning with the
	// body; stops stay (they plant the feet the standing idle then holds).
	const TCHAR* const PawnDatabaseNames[] = {
		TEXT("PSD_Dense_Stand_Walk_Loops"),
		TEXT("PSD_Dense_Stand_Walk_Stops"),
		TEXT("PSD_Dense_Stand_Run_Loops"),
		TEXT("PSD_Dense_Stand_Run_Stops"),
		TEXT("PSD_Dense_Stand_Sprint_Loops"),
		TEXT("PSD_Dense_Stand_Sprint_Stops"),
		// Crouched (C, sneed 2026-11-30): its walk loops and stops; standing still crouched plays the crouch idle loop.
		TEXT("PSD_Dense_Crouch_Walk_Loops"),
		TEXT("PSD_Dense_Crouch_Walk_Stops"),
	};
	const TCHAR* const PawnDatabaseFolder = TEXT("/Game/Characters/UEFN_Mannequin/Animations/MotionMatchingData/Databases/Dense/");

	uint32 PawnKey(colony::Entity Thing)
	{
		return static_cast<uint32>(entt::to_integral(Thing));
	}

	/** Ground speed of a loop from its root motion, cm per second. */
	float PawnLoopSpeed(const UAnimSequence* Loop, float Fallback)
	{
		if (!Loop || Loop->GetPlayLength() <= 0.0f)
		{
			return Fallback;
		}
		const FTransform Motion = Loop->ExtractRootMotionFromRange(0.0, Loop->GetPlayLength(), FAnimExtractContext());
		const float Speed = Motion.GetTranslation().Size2D() / Loop->GetPlayLength();
		return Speed > 10.0f ? Speed : Fallback;
	}
}

bool USimPawnSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId USimPawnSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USimPawnSubsystem, STATGROUP_Tickables);
}

void USimPawnSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &USimPawnSubsystem::OnSimEvent);
		CrossedHandle = Bridge->OnCrossed.AddUObject(this, &USimPawnSubsystem::OnCrossed);
		PassedHandle = Bridge->OnPassed.AddUObject(this, &USimPawnSubsystem::OnPassed);
		EventSource = Bridge;
	}
}

void USimPawnSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = EventSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
		Bridge->OnCrossed.Remove(CrossedHandle);
		Bridge->OnPassed.Remove(PassedHandle);
	}
	// The world is going away and takes the actors with it.
	Pawns.Reset();
	BeyondPawns.Maps.Reset();
	LastSim = nullptr;
	Super::Deinitialize();
}

void USimPawnSubsystem::LoadAssets()
{
	if (bAssetsTried)
	{
		return;
	}
	bAssetsTried = true;
	BodyMesh = LoadObject<USkeletalMesh>(nullptr, PawnBodyMeshPath);
	IdleLoops.Reset();
	IdleFeet.Reset();
	for (const FPawnStandIdle& Stand : PawnStandIdles)
	{
		if (UAnimSequence* Idle = LoadObject<UAnimSequence>(nullptr, Stand.Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			IdleLoops.Add(Idle);
			IdleFeet.Add(Stand.Feet);
		}
		else
		{
			UE_LOG(LogSimPawns, Warning, TEXT("Standing idle missing (run -run=MakeHumanArt -Clips): %s"), Stand.Path);
		}
	}
	if (IdleLoops.IsEmpty())
	{
		UE_LOG(LogSimPawns, Warning, TEXT("No Mixamo standing idle (run -run=MakeHumanArt -Clips): standing pawns use the sample's idle"));
		if (UAnimSequence* Idle = LoadObject<UAnimSequence>(nullptr, PawnIdlePath))
		{
			IdleLoops.Add(Idle);
			IdleFeet.Add(0);
		}
	}
	IdleLoop = IdleLoops.IsEmpty() ? nullptr : IdleLoops[0].Get();
	WalkLoop = LoadObject<UAnimSequence>(nullptr, PawnWalkPath);
	RunLoop = LoadObject<UAnimSequence>(nullptr, PawnRunPath);
	CrouchPose = LoadObject<UAnimSequence>(nullptr, PawnCrouchPath);
	for (const TCHAR* Name : PawnDatabaseNames)
	{
		const FString Path = FString::Printf(TEXT("%s%s.%s"), PawnDatabaseFolder, Name, Name);
		if (const UPoseSearchDatabase* Database = LoadObject<UPoseSearchDatabase>(nullptr, *Path))
		{
			Databases.Add(Database);
		}
		else
		{
			UE_LOG(LogSimPawns, Warning, TEXT("Motion matching database missing: %s"), *Path);
		}
	}
	WalkLoopSpeed = PawnLoopSpeed(WalkLoop, 150.0f);
	RunLoopSpeed = PawnLoopSpeed(RunLoop, 400.0f);
	bAssetsLoaded = BodyMesh && IdleLoop && WalkLoop && RunLoop && !Databases.IsEmpty();
	if (bAssetsLoaded)
	{
		UE_LOG(LogSimPawns, Display, TEXT("Pawn animation: %d motion matching databases, walk loop %.0f cm/s, run loop %.0f cm/s, %d standing idles (first %s)"),
			Databases.Num(), WalkLoopSpeed, RunLoopSpeed, IdleLoops.Num(), *IdleLoop->GetName());
	}
	else
	{
		UE_LOG(LogSimPawns, Error, TEXT("Pawn assets missing (mesh %d, loops %d %d %d, %d databases): is the Game Animation Sample in game/Content?"),
			BodyMesh != nullptr, IdleLoop != nullptr, WalkLoop != nullptr, RunLoop != nullptr, Databases.Num());
	}
}

namespace
{
	/** Loads a generated looks asset by name, or null (without a warning) if it isn't there. */
	template <typename T>
	T* PawnLoadLooksAsset(const FString& Name)
	{
		const FString Package = FString(PawnLooksFolder) / Name;
		return FPackageName::DoesPackageExist(Package) ? LoadObject<T>(nullptr, *PawnLooksAssetPath(Name)) : nullptr;
	}

	FLinearColor PawnLinear(const colony::LooksColor& C)
	{
		return FLinearColor::FromSRGBColor(FColor(FMath::RoundToInt32(FMath::Clamp(C.r, 0.0f, 1.0f) * 255.0f),
			FMath::RoundToInt32(FMath::Clamp(C.g, 0.0f, 1.0f) * 255.0f), FMath::RoundToInt32(FMath::Clamp(C.b, 0.0f, 1.0f) * 255.0f)));
	}
}

TArray<TPair<FName, float>> FSimPawnLooks::MorphWeights() const
{
	TArray<TPair<FName, float>> Out;
	for (const TPair<FName, FString>& Type : PawnLooksBodyTypes())
	{
		Out.Add({Type.Key, 0.0f});
	}
	// Build (thin, normal, heavy) and stature (short, medium, tall) pick a cell of the gender's grid; the medium normal
	// corner of the male grid is Kellan's own body (no morph).
	const float B = FMath::Clamp(FMath::Abs(Weight), 0.0f, 1.0f);
	const float S = FMath::Clamp(FMath::Abs(Stature), 0.0f, 1.0f);
	const int32 Build = Weight < 0.0f ? -1 : 1;
	const int32 Tallness = Stature < 0.0f ? -1 : 1;
	const TPair<FName, float> Corners[] = {
		{PawnLooksBodyMorph(bFemale, 0, 0), (1.0f - S) * (1.0f - B)},
		{PawnLooksBodyMorph(bFemale, 0, Build), (1.0f - S) * B},
		{PawnLooksBodyMorph(bFemale, Tallness, 0), S * (1.0f - B)},
		{PawnLooksBodyMorph(bFemale, Tallness, Build), S * B},
	};
	for (const TPair<FName, float>& Corner : Corners)
	{
		if (TPair<FName, float>* Found = Out.FindByPredicate([&](const TPair<FName, float>& M) { return M.Key == Corner.Key; }))
		{
			Found->Value += Corner.Value;
		}
	}
	return Out;
}

TArray<TPair<FName, float>> FSimPawnLooks::FaceMorphWeights() const
{
	if (!FacePreset.IsEmpty())
	{
		// The preset is the whole face: no female shift, sliders at the average.
		return {{PawnFacesMorphFemale, 0.0f}, {PawnFacesMorphShape, 0.0f}, {PawnFacesMorphBrow, 0.0f}, {PawnFacesMorphNose, 0.0f}, {PawnFacesMorphJaw, 0.0f},
			{PawnFacesPresetMorph(bFemale, FacePreset), 1.0f}};
	}
	const auto Slider = [](float Value) { return FMath::Clamp(Value, 0.0f, 1.0f) * 2.0f - 1.0f; };
	return {{PawnFacesMorphFemale, bFemale ? 1.0f : 0.0f}, {PawnFacesMorphShape, Slider(FaceShape)}, {PawnFacesMorphBrow, Slider(Brow)},
		{PawnFacesMorphNose, Slider(Nose)}, {PawnFacesMorphJaw, Slider(Jaw)}};
}

FSimPawnLooks USimPawnSubsystem::MakeLooks(const colony::PawnLooksView& View, const colony::DefDatabase* Defs)
{
	FSimPawnLooks Looks;
	Looks.Height = FMath::Clamp(View.height, 0.5f, 1.5f);
	Looks.Weight = FMath::Clamp(View.weight, -1.0f, 1.0f);
	Looks.bFemale = View.female;
	// Stature: where the height falls in the gender's range (LooksRules heightMale / heightFemale); hulks are a little taller.
	{
		const char* const Key = View.female ? "heightFemale" : "heightMale";
		const colony::Def* Rules = Defs ? Defs->find("Rules", "LooksRules") : nullptr;
		const float Low = Rules ? static_cast<float>(Rules->numberAt(Key, 0, View.female ? 0.88 : 0.95)) : (View.female ? 0.88f : 0.95f);
		const float High = Rules ? static_cast<float>(Rules->numberAt(Key, 1, View.female ? 0.97 : 1.05)) : (View.female ? 0.97f : 1.05f);
		Looks.Stature = High > Low ? FMath::Clamp((Looks.Height - (Low + High) * 0.5f) / ((High - Low) * 0.5f), -1.0f, 1.0f) : 0.0f;
	}
	Looks.Skin = PawnLinear(View.skin);
	Looks.Hair = PawnLinear(View.hair);
	Looks.FaceShape = View.faceShape;
	Looks.Brow = View.brow;
	Looks.Nose = View.nose;
	Looks.Jaw = View.jaw;
	Looks.Eyes = FColor(FMath::RoundToInt32(FMath::Clamp(View.eyes.r, 0.0f, 1.0f) * 255.0f), FMath::RoundToInt32(FMath::Clamp(View.eyes.g, 0.0f, 1.0f) * 255.0f),
		FMath::RoundToInt32(FMath::Clamp(View.eyes.b, 0.0f, 1.0f) * 255.0f));
	Looks.HairStyle = UTF8_TO_TCHAR(View.hairStyle.c_str());
	Looks.Beard = UTF8_TO_TCHAR(View.beard.c_str());
	Looks.BodyHair = FMath::Clamp(View.bodyHair, 0.0f, 1.0f);
	const auto Marks = [](const std::vector<colony::LooksMark>& From, TArray<FSimPawnMark>& To)
	{
		for (const colony::LooksMark& Mark : From)
		{
			To.Add({static_cast<uint8>(Mark.region), Mark.style, Mark.u, Mark.v, Mark.size});
		}
	};
	Marks(View.tattoos, Looks.Tattoos);
	Marks(View.scars, Looks.Scars);
	if (Defs && View.lineage.valid())
	{
		// Horns are a gene of the lineage (X1): the last of its genes that has them.
		const colony::Def& Lineage = Defs->get(View.lineage);
		const colony::Def* HornGene = colony::lineageGeneWith(*Defs, Lineage, "visual.horns.length");
		Looks.HornLength = HornGene ? static_cast<float>(HornGene->number("visual.horns.length", 0.0) * 100.0) : 0.0f;
		if (HornGene && Looks.HornLength > 0.0f)
		{
			Looks.HornRadius = static_cast<float>(HornGene->number("visual.horns.radius", 0.03) * 100.0);
			Looks.HornSpread = static_cast<float>(HornGene->number("visual.horns.spread", 0.05) * 100.0);
			Looks.HornColor = PawnLinear(colony::LooksColor{static_cast<float>(HornGene->numberAt("visual.horns.color", 0, 0.1)),
				static_cast<float>(HornGene->numberAt("visual.horns.color", 1, 0.08)), static_cast<float>(HornGene->numberAt("visual.horns.color", 2, 0.07))});
		}
	}
	return Looks;
}

int32 USimPawnSubsystem::RandomPersonSeed(const colony::PawnLooksView& View)
{
	uint32 Hash = 0x5EED0001u;
	const auto Mix = [&Hash](float Value) { Hash = HashCombineFast(Hash, GetTypeHash(FMath::RoundToInt32(Value * 10000.0f))); };
	Mix(View.height);
	Mix(View.weight);
	Mix(View.faceShape);
	Mix(View.brow);
	Mix(View.nose);
	Mix(View.jaw);
	Mix(View.skin.r);
	Mix(View.skin.g);
	Mix(View.skin.b);
	Mix(View.hair.r);
	Mix(View.hair.g);
	Mix(View.hair.b);
	Mix(View.eyes.r);
	Mix(View.eyes.g);
	Mix(View.eyes.b);
	Hash = HashCombineFast(Hash, GetTypeHash(FString(UTF8_TO_TCHAR(View.hairStyle.c_str()))));
	return static_cast<int32>(Hash & 0x7FFFFFFFu);
}

namespace
{
	/** How torn a piece with this share of its hit points looks: whole above 70%, in tatters at none, in sixteenths. */
	float PawnWearOf(float Whole)
	{
		const float Wear = FMath::Clamp((0.7f - Whole) / 0.7f, 0.0f, 1.0f);
		return FMath::RoundToFloat(Wear * 16.0f) * (1.0f / 16.0f);
	}

	/** How a garment tears (FSimWornPiece::Tear), by what it is made of: a plate cracks (armour, and anything of metal, wood or
	 *  composite), hide tears as leather, cloth frays. `visual.tear` (Woven, Knit, Leather, Plate) says what the def itself can't:
	 *  that a T-shirt is knitted, that a flak jacket is cloth. A knitted thing made of hide is still leather. */
	uint8 PawnTearOf(const colony::Def& Def, const colony::Def* Stuff)
	{
		const std::string Said = Def.text("visual.tear");
		uint8 Tear = Said == "Knit" ? 2 : (Said == "Leather" ? 3 : (Said == "Plate" || (Said.empty() && Def.text("gear.kind") == "Armour") ? 4 : 1));
		for (size_t C = 0; Stuff && C < Stuff->count("stuffProps.categories"); ++C)
		{
			const std::string Category = Stuff->textAt("stuffProps.categories", C);
			if (Category == "Leathery")
			{
				Tear = Tear == 4 ? Tear : 3;
			}
			else if (Category == "Metallic" || Category == "Woody" || Category == "Composite")
			{
				Tear = 4;
			}
		}
		return Tear;
	}

	const colony::ApparelView* PawnApparelAt(const colony::Snapshot& Snapshot, const colony::ThingView& View, uint32 Index)
	{
		const size_t At = static_cast<size_t>(View.firstApparel) + Index;
		return At < Snapshot.apparel.size() ? &Snapshot.apparel[At] : nullptr;
	}
}

uint64 USimPawnSubsystem::ApparelKey(const colony::Snapshot& Snapshot, const colony::ThingView& View)
{
	uint64 Key = 1469598103934665603ULL;
	const auto Mix = [&Key](uint64 Value) { Key = (Key ^ Value) * 1099511628211ULL; };
	Mix(View.apparelCount);
	Mix(View.swimwear ? 2u : View.hideGear ? 1u : 0u);
	Mix(View.eggBare ? 1u : 0u);
	for (size_t Slot = 0; Slot < View.look.looks.size(); ++Slot)
	{
		Mix((static_cast<uint64>(View.look.looks[Slot].value) << 8) | View.look.colours[Slot]);
	}
	for (uint32 I = 0; I < View.apparelCount; ++I)
	{
		if (const colony::ApparelView* Piece = PawnApparelAt(Snapshot, View, I))
		{
			Mix(entt::to_integral(Piece->item));
			Mix(Piece->def.value);
			Mix(Piece->stuff.value);
			Mix(static_cast<uint64>(PawnWearOf(FMath::Min(Piece->durability, Piece->hitPointShare)) * 16.0f + 0.5f));
		}
	}
	return Key;
}

FSimPawnApparel USimPawnSubsystem::MakeApparel(const colony::Snapshot& Snapshot, const colony::ThingView& View, const colony::DefDatabase* Defs)
{
	FSimPawnApparel Out;
	if (Defs && View.swimwear)
	{
		// In a swimsuit or trunks instead of its clothes (docs/design/pools.md "Swimwear"): made up here from the look in
		// PoolRules, on the path real clothes take. Each pawn keeps its own colour.
		static const FColor Colours[] = {FColor(20, 60, 120), FColor(150, 30, 36), FColor(18, 104, 98), FColor(34, 34, 38), FColor(196, 92, 24), FColor(92, 44, 110),
			FColor(24, 88, 48), FColor(190, 150, 40)};
		colony::Snapshot Dressed;
		colony::ThingView Shown = View;
		colony::ApparelView Suit;
		Suit.item = static_cast<colony::Entity>(0x7FFE0000u);
		Suit.def = Defs->idOf("Rules", "PoolRules");
		if (!Suit.def.valid())
		{
			return Out;
		}
		Dressed.apparel.push_back(Suit);
		Shown.firstApparel = 0;
		Shown.apparelCount = 1;
		Shown.swimwear = false;
		Shown.hideGear = false;
		Out = MakeApparel(Dressed, Shown, Defs);
		const uint32 Who = static_cast<uint32>(entt::to_integral(View.id)) * 2654435761u;
		for (FSimWornPiece& Piece : Out.Pieces)
		{
			Piece.Puff = 0.0f;  // cut on the skin already
			Piece.bFixedColour = true;
			Piece.FixedColour = FLinearColor(Colours[(Who >> 9) % UE_ARRAY_COUNT(Colours)]);
		}
		return Out;
	}
	if (!Defs || View.hideGear) // the look-only switch: worn gear still counts, it just isn't drawn
	{
		return Out;
	}
	// For hiding clothes under armour (below): each piece's body part groups, layer, and whether it is armour.
	struct FPawnCoverInfo
	{
		TSet<FString> Groups;
		int32 Rank = 0;
		bool bArmour = false;
		bool bKeep = false;
	};
	TArray<FPawnCoverInfo> Cover;
	// What its outfit has them drawn as (docs/design/casual-clothes.md "Looks"): the same pieces, unless a look is chosen.
	std::vector<colony::DefId> WornDefs;
	for (uint32 I = 0; I < View.apparelCount; ++I)
	{
		const colony::ApparelView* WornPiece = PawnApparelAt(Snapshot, View, I);
		WornDefs.push_back(WornPiece ? WornPiece->def : colony::DefId{});
	}
	const colony::Def* LookRules = View.look.any() ? Defs->find("Rules", "LookRules") : nullptr;
	for (const colony::DrawnGarment& Drawn : colony::drawnGarments(*Defs, WornDefs, View.look))
	{
		const colony::ApparelView* Piece = PawnApparelAt(Snapshot, View, Drawn.piece);
		if (!Piece || !Piece->def.valid() || Piece->def.value >= Defs->size())
		{
			continue;
		}
		const colony::Def& Def = Defs->get(Piece->def);
		FSimWornPiece Worn;
		const colony::Def* Look = Drawn.look.valid() && Drawn.look.value < Defs->size() ? &Defs->get(Drawn.look) : nullptr;
		Worn.Item = static_cast<uint32>(entt::to_integral(Piece->item)) ^ (Drawn.second ? 0x80000000u : 0u);  // one worn piece, two garments
		Worn.Def = Piece->def.value;
		Worn.Stuff = Piece->stuff.value;
		Worn.Wear = PawnWearOf(FMath::Min(Piece->durability, Piece->hitPointShare));
		Worn.bHidesHair = Def.flag("apparel.hidesHair", false);
		bool bOverLegs = false;
		bool bUnderShell = false;
		bool bOverTorso = false;
		int32 LayerRank = 0;
		for (size_t G = 0; G < Def.count("apparel.bodyPartGroups"); ++G)
		{
			const std::string Group = Def.textAt("apparel.bodyPartGroups", G);
			bOverLegs = bOverLegs || Group == "Legs";
			bOverTorso = bOverTorso || Group == "Torso";
		}
		for (size_t L = 0; L < Def.count("apparel.layers"); ++L)
		{
			const std::string Layer = Def.textAt("apparel.layers", L);
			LayerRank = FMath::Max(LayerRank, Layer == "Shell" ? 2 : (Layer == "Middle" ? 1 : 0));
			bUnderShell = bUnderShell || Def.textAt("apparel.layers", L) != "Shell";
			Worn.bHeadwear = Worn.bHeadwear || Def.textAt("apparel.layers", L) == "Overhead";
		}
		if (Look)
		{
			const std::string Covers = Look->text("covers");
			bOverTorso = Covers != "Lower";
			bOverLegs = Covers == "Both" || Covers == "Lower";
		}
		Worn.bCoversCrotch = bOverLegs && bUnderShell;
		if (View.eggBare && bOverLegs && !bOverTorso)
		{
			continue;  // off while she lays an egg (docs/design/egg-laying.md); a one-piece stays on
		}
		{
			FPawnCoverInfo& Info = Cover.AddDefaulted_GetRef();
			for (size_t G = 0; G < Def.count("apparel.bodyPartGroups"); ++G)
			{
				Info.Groups.Add(UTF8_TO_TCHAR(Def.textAt("apparel.bodyPartGroups", G).c_str()));
			}
			if (Look && bOverTorso && bOverLegs)
			{
				Info.Groups.Add(TEXT("Legs"));  // a dress drawn on a shirt: armour hides it only if it covers the legs too
			}
			Info.Rank = LayerRank;
			Info.bArmour = Def.text("gear.kind") == "Armour";
			// Headwear, rigid props and pieces marked visual.showUnderArmour are always drawn.
			Info.bKeep = Worn.bHeadwear || Def.flag("visual.showUnderArmour", false) || !Def.text("visual.headProp.mesh").empty() || !Def.text("visual.backProp.mesh").empty();
		}
		// Puff (cm along the normal): tops sit over waistbands and belts; legwear sits over the skin kept
		// at its top edge (the cover bake keeps skin near uncovered skin, which pokes through a waistband
		// left bare by a short top).
		Worn.Puff = (bOverTorso ? 0.0f : (bOverLegs ? 0.8f : 0.0f)) + 0.6f * static_cast<float>(LayerRank);
		Worn.PuffWaist = bOverTorso ? 1.5f : 0.0f;
		Worn.bTuckIn = bOverTorso && !bOverLegs && LayerRank == 0;
		Worn.bLegwear = bOverLegs && !bOverTorso && LayerRank < 2;
		if (Piece->stuff.valid() && Piece->stuff.value < Defs->size())
		{
			const colony::Def& Stuff = Defs->get(Piece->stuff);
			if (Stuff.count("visual.color") >= 3)
			{
				Worn.bHasTint = true;
				Worn.Tint = VisualMesh::ReadColor(Stuff, "visual.color", FLinearColor::White);
			}
		}
		Worn.Tear = PawnTearOf(Look ? *Look : Def, Piece->stuff.valid() && Piece->stuff.value < Defs->size() ? &Defs->get(Piece->stuff) : nullptr);
		if (Def.count("visual.wornColor") >= 3)
		{
			Worn.bFixedColour = true;
			Worn.FixedColour = FLinearColor(FColor(FMath::RoundToInt32(FMath::Clamp(Def.numberAt("visual.wornColor", 0, 1.0), 0.0, 1.0) * 255.0),
				FMath::RoundToInt32(FMath::Clamp(Def.numberAt("visual.wornColor", 1, 1.0), 0.0, 1.0) * 255.0),
				FMath::RoundToInt32(FMath::Clamp(Def.numberAt("visual.wornColor", 2, 1.0), 0.0, 1.0) * 255.0)));
		}
		if (Drawn.colour > 0 && LookRules && Drawn.colour <= LookRules->count("colours"))
		{
			const std::string Dye = "colours." + std::to_string(Drawn.colour - 1) + ".color";
			Worn.bFixedColour = true;
			Worn.FixedColour = VisualMesh::ReadColor(*LookRules, Dye.c_str(), FLinearColor::White);
		}
		// MakeHuman bodies: the cuts this piece can be drawn as ("visual.cuts": ["Garment", "Top+Trousers", ...]).
		const size_t CutCount = Def.count("visual.cuts");
		for (size_t C = 0; C < CutCount; ++C)
		{
			const std::string Cut = Def.text(("visual.cuts." + std::to_string(C)).c_str());
			if (!Cut.empty())
			{
				Worn.Cuts.Add(UTF8_TO_TCHAR(Cut.c_str()));
			}
		}
		if (Look)
		{
			Worn.RealCuts = MoveTemp(Worn.Cuts);
			Worn.Cuts.Reset();
			for (size_t C = 0; C < Look->count("visual.cuts"); ++C)
			{
				Worn.Cuts.Add(UTF8_TO_TCHAR(Look->textAt("visual.cuts", C).c_str()));
			}
			if (Drawn.second)
			{
				Worn.RealCuts.Reset();  // the other half brings the whole piece back
			}
		}
		for (size_t M = 0; M < Def.count("visual.suit.meshes"); ++M)
		{
			Worn.SuitMeshes.Add(UTF8_TO_TCHAR(Def.textAt("visual.suit.meshes", M).c_str()));
		}
		for (size_t H = 0; H < Def.count("visual.suit.hides"); ++H)
		{
			Worn.SuitHides.Add(UTF8_TO_TCHAR(Def.textAt("visual.suit.hides", H).c_str()));
		}
		Worn.SuitBody = colony::suitBodyOf(Def);
		Worn.SuitBackCm = 100.0f * static_cast<float>(Def.number("visual.suit.back", 0.0));
		Worn.HeadProp = UTF8_TO_TCHAR(Def.text("visual.headProp.mesh").c_str());
		Worn.HeadPropAt = FVector(Def.numberAt("visual.headProp.at", 0, 0.0), Def.numberAt("visual.headProp.at", 1, 0.0), Def.numberAt("visual.headProp.at", 2, 0.0));
		Worn.HeadPropYaw = static_cast<float>(Def.number("visual.headProp.yaw", 0.0));
		Worn.HeadPropScale = static_cast<float>(Def.number("visual.headProp.scale", 1.0));
		Worn.bHeadPropKeepsHair = Def.flag("visual.headProp.keepHair");
		Worn.BackProp = UTF8_TO_TCHAR(Def.text("visual.backProp.mesh").c_str());
		if (!Worn.BackProp.IsEmpty())
		{
			const std::string BackBone = Def.text("visual.backProp.bone", "spine_03");
			Worn.BackPropBone = FName(UTF8_TO_TCHAR(BackBone.c_str()));
			Worn.BackPropAt = FVector(Def.numberAt("visual.backProp.at", 0, 0.0), Def.numberAt("visual.backProp.at", 1, 0.0), Def.numberAt("visual.backProp.at", 2, 0.0));
			Worn.BackPropTurn = FRotator(Def.numberAt("visual.backProp.turn", 0, 0.0), Def.numberAt("visual.backProp.turn", 1, 0.0), Def.numberAt("visual.backProp.turn", 2, 0.0));
			Worn.BackPropScale = static_cast<float>(Def.number("visual.backProp.scale", 1.0));
			const size_t FlameCount = Def.count("visual.backProp.flames");
			for (size_t F = 0; F < FlameCount; ++F)
			{
				const std::string Flame = Def.textAt("visual.backProp.flames", F);
				if (!Flame.empty())
				{
					Worn.BackPropFlames.Add(UTF8_TO_TCHAR(Flame.c_str()));
				}
			}
		}
		const size_t Count = Def.count("visual.worn");
		for (size_t M = 0; M < Count; ++M)
		{
			const std::string Base = "visual.worn." + std::to_string(M);
			FSimWornMesh Mesh;
			Mesh.Path = UTF8_TO_TCHAR(Def.text((Base + ".mesh").c_str()).c_str());
			const std::string Bone = Def.text((Base + ".bone").c_str());
			Mesh.Bone = Bone.empty() ? NAME_None : FName(UTF8_TO_TCHAR(Bone.c_str()));
			if (!Mesh.Path.IsEmpty())
			{
				Worn.Meshes.Add(MoveTemp(Mesh));
			}
		}
		if (Drawn.second)
		{
			// The legwear half of a one-piece: only a garment, the rest is on the first half already.
			Worn.SuitMeshes.Reset();
			Worn.SuitHides.Reset();
			Worn.HeadProp.Reset();
			Worn.BackProp.Reset();
			Worn.Meshes.Reset();
		}
		Out.Pieces.Add(MoveTemp(Worn));
	}
	// Clothes under armour are not drawn (sneed 2026-12-10: "clothes are hidden visually when you wear armor! unless stated
	// otherwise"; trousers showed through marine armour's legs). A piece goes when armour on a higher layer covers every
	// one of its body part groups (a shirt's sleeves still show beside a flak vest); it is still worn, only not drawn.
	if (Cover.Num() == Out.Pieces.Num())
	{
		TArray<FSimWornPiece> Shown;
		for (int32 P = 0; P < Out.Pieces.Num(); ++P)
		{
			bool bHidden = false;
			if (!Cover[P].bKeep && !Cover[P].Groups.IsEmpty())
			{
				TSet<FString> Covered;
				for (int32 A = 0; A < Cover.Num(); ++A)
				{
					if (A != P && Cover[A].bArmour && Cover[A].Rank > Cover[P].Rank)
					{
						Covered.Append(Cover[A].Groups);
					}
				}
				bHidden = Cover[P].Groups.Difference(Covered).IsEmpty();
			}
			if (!bHidden)
			{
				Shown.Add(MoveTemp(Out.Pieces[P]));
			}
		}
		Out.Pieces = MoveTemp(Shown);
	}
	return Out;
}

UObject* USimPawnSubsystem::GetClothesAsset(const FString& Path)
{
	if (const TObjectPtr<UObject>* Found = ClothesAssets.Find(Path))
	{
		return *Found;
	}
	UObject* Asset = LoadObject<UObject>(nullptr, *Path);
	ClothesAssets.Add(Path, Asset);
	if (!Asset)
	{
		UE_LOG(LogSimPawns, Warning, TEXT("Clothes mesh %s is missing: run python tools/clothes_art.py and the ClothesArt commandlet (docs/design/looks.md)"), *Path);
	}
	return Asset;
}

USkeletalMesh* USimPawnSubsystem::GetMorphMesh(const USkeletalMesh* Original)
{
	if (!Original)
	{
		return nullptr;
	}
	if (const TObjectPtr<USkeletalMesh>* Found = MorphMeshes.Find(Original->GetFName()))
	{
		return *Found;
	}
	USkeletalMesh* Mesh = PawnLoadLooksAsset<USkeletalMesh>(PawnLooksMorphMeshName(Original->GetName()));
	MorphMeshes.Add(Original->GetFName(), Mesh);
	if (!Mesh && !bLooksMissingLogged && Original->GetName() == TEXT("m_med_nrw_body"))
	{
		bLooksMissingLogged = true;
		UE_LOG(LogSimPawns, Warning, TEXT("No pawn looks assets in %s: run the PawnLooks commandlet (docs/design/looks.md); pawns all look like Kellan"),
			PawnLooksFolder);
	}
	return Mesh;
}

UMaterialInterface* USimPawnSubsystem::GetSkinMaterial(const UMaterialInterface* Original)
{
	if (!Original)
	{
		return nullptr;
	}
	if (const TObjectPtr<UMaterialInterface>* Found = SkinMaterials.Find(Original->GetFName()))
	{
		return *Found;
	}
	UMaterialInterface* Material = GetShinySkin(PawnLoadLooksAsset<UMaterialInterface>(PawnLooksSkinInstanceName(Original->GetName())));
	SkinMaterials.Add(Original->GetFName(), Material);
	return Material;
}

void USimPawnSubsystem::ReadSkinShine()
{
	bSkinShineRead = true;
	const USimSubsystem* Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	FString Text;
	TSharedPtr<FJsonObject> Root;
	const TSharedPtr<FJsonObject>* Skin = nullptr;
	if (Bridge && FFileHelper::LoadFileToString(Text, *(Bridge->GetDataRoot() / TEXT("look.json"))) &&
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid() && Root->TryGetObjectField(TEXT("skin"), Skin))
	{
		double Value = 0.0;
		if ((*Skin)->TryGetNumberField(TEXT("roughness"), Value))
		{
			SkinRoughness = static_cast<float>(Value);
		}
		if ((*Skin)->TryGetNumberField(TEXT("specular"), Value))
		{
			SkinSpecular = static_cast<float>(Value);
		}
	}
	UE_LOG(LogSimPawns, Display, TEXT("Skin shine: roughness %.2f, specular %.2f (negative keeps the material's own)"), SkinRoughness, SkinSpecular);
}

void USimPawnSubsystem::ApplySkinShine(UMaterialInstanceDynamic* Instance)
{
	if (!Instance)
	{
		return;
	}
	if (!bSkinShineRead)
	{
		ReadSkinShine();
	}
	const float RoughnessOverride = GPawnsSkinRoughness.GetValueOnGameThread();
	const float SpecularOverride = GPawnsSkinSpecular.GetValueOnGameThread();
	const float Roughness = RoughnessOverride >= 0.0f ? RoughnessOverride : SkinRoughness;
	const float Specular = SpecularOverride >= 0.0f ? SpecularOverride : SkinSpecular;
	if (Roughness >= 0.0f)
	{
		Instance->SetScalarParameterValue(TEXT("Roughness"), Roughness);
	}
	if (Specular >= 0.0f)
	{
		Instance->SetScalarParameterValue(TEXT("Specular"), Specular);
	}
}

UMaterialInterface* USimPawnSubsystem::GetShinySkin(UMaterialInterface* Skin)
{
	if (!Skin)
	{
		return nullptr;
	}
	if (const TObjectPtr<UMaterialInstanceDynamic>* Found = ShinySkins.Find(Skin))
	{
		return *Found;
	}
	// Only our skins (M_PawnSkin and its instances) have these two parameters.
	float Unused = 0.0f;
	if (!Skin->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Roughness")), Unused))
	{
		return Skin;
	}
	UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Skin, this);
	ApplySkinShine(Instance);
	ShinySkins.Add(Skin, Instance);
	return Instance;
}

UMaterialInterface* USimPawnSubsystem::GetClothMaterial(const UMaterialInterface* Original)
{
	if (!Original)
	{
		return nullptr;
	}
	if (const TObjectPtr<UMaterialInterface>* Found = ClothMaterials.Find(Original->GetFName()))
	{
		return *Found;
	}
	UMaterialInterface* Material = PawnLoadLooksAsset<UMaterialInterface>(PawnLooksClothInstanceName(Original->GetName()));
	ClothMaterials.Add(Original->GetFName(), Material);
	return Material;
}

UStaticMesh* USimPawnSubsystem::GetHornMesh()
{
	if (!bHornTried)
	{
		bHornTried = true;
		HornMesh = PawnLoadLooksAsset<UStaticMesh>(PawnLooksHornMesh);
	}
	return HornMesh;
}

USkeletalMesh* USimPawnSubsystem::GetMakeHumanMesh(const FString& Name, UIKRetargeter*& OutRetargeter)
{
	OutRetargeter = nullptr;
	for (const TCHAR* Folder : {MakeHumanFolder, MakeHumanLocalFolder})
	{
		if (FPackageName::DoesPackageExist(FString(Folder) / MakeHumanMeshName(Name)))
		{
			OutRetargeter = LoadObject<UIKRetargeter>(nullptr, *MakeHumanAssetPath(Folder, MakeHumanRetargeterName(Name)));
			return LoadObject<USkeletalMesh>(nullptr, *MakeHumanAssetPath(Folder, MakeHumanMeshName(Name)));
		}
	}
	return nullptr;
}

UObject* USimPawnSubsystem::GetFacesAsset(const FString& Name)
{
	if (const TObjectPtr<UObject>* Found = FacesAssets.Find(Name))
	{
		return *Found;
	}
	const FString Package = FString(PawnFacesFolder) / Name;
	UObject* Asset = FPackageName::DoesPackageExist(Package) ? LoadObject<UObject>(nullptr, *PawnFacesAssetPath(Name)) : nullptr;
	FacesAssets.Add(Name, Asset);
	if (!Asset && !bFacesMissingLogged && Name.StartsWith(TEXT("SK_Face_")))
	{
		bFacesMissingLogged = true;
		UE_LOG(LogSimPawns, Warning, TEXT("No pawn faces assets in %s: run the PawnFaces commandlet (docs/design/looks.md); pawns keep Kellan's face and hair"),
			PawnFacesFolder);
	}
	return Asset;
}

const colony::MotionBook& USimPawnSubsystem::GetMotionBook()
{
	const USimSubsystem* Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
	if (Defs && Defs != MotionBookDefs)
	{
		MotionBook = colony::MotionBook::read(*Defs);
		MotionBookDefs = Defs;
		MotionClips.Reset();
	}
	return MotionBook;
}

UAnimSequence* USimPawnSubsystem::GetMotionClip(int32 Take)
{
	if (const TObjectPtr<UAnimSequence>* Found = MotionClips.Find(Take))
	{
		return *Found;
	}
	if (Take < 0 || Take >= static_cast<int32>(MotionBook.takes.size()))
	{
		return nullptr;
	}
	const FString Name = UTF8_TO_TCHAR(MotionBook.takes[static_cast<size_t>(Take)].name.c_str());
	const FString Path = FString::Printf(TEXT("/Game/Rim3D/Generated/Animations/%s/A_%s.A_%s"), *Name, *Name, *Name);
	UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Clip)
	{
		UE_LOG(LogTemp, Warning, TEXT("Everyday motions: no clip at %s (MakeHumanArt -Clips makes it): the older motion plays"), *Path);
	}
	MotionClips.Add(Take, Clip);
	return Clip;
}

UAnimSequence* USimPawnSubsystem::GetActionAnimation(colony::PawnAction Action) const
{
	switch (Action)
	{
		case colony::PawnAction::PickUp:
		case colony::PawnAction::PutDown:
		case colony::PawnAction::Eat:
		case colony::PawnAction::LieDown:
		case colony::PawnAction::GetUp:
		case colony::PawnAction::Build:
		case colony::PawnAction::Deconstruct:
		case colony::PawnAction::Cook:
			return CrouchPose;
		default:
			break;
	}
	// Everything else (a block, a dodge, a reload, a weapon switch, a throw, an alert, a dive for cover...) has no
	// crouch: it used to fall through to it, so fighters ducked for half a second whenever they parried, reloaded or
	// called out, and slid along the ground on crouched legs if they moved meanwhile (sneed 2026-11-22: "if enemies
	// crouch and move they slide").
	return nullptr;
}

USkeletalMesh* USimPawnSubsystem::GetSuitMesh(const FString& Piece)
{
	const FString Name = MakeHumanSuitName(Piece);
	if (const TObjectPtr<USkeletalMesh>* Found = GarmentMeshes.Find(Name))
	{
		return *Found;
	}
	USkeletalMesh* Mesh = nullptr;
	if (FPackageName::DoesPackageExist(FString(MakeHumanSuitFolder) / Name))
	{
		Mesh = LoadObject<USkeletalMesh>(nullptr, *MakeHumanAssetPath(MakeHumanSuitFolder, Name));
	}
	GarmentMeshes.Add(Name, Mesh);
	return Mesh;
}

USkeletalMesh* USimPawnSubsystem::GetGarmentMesh(const FString& Base, const FString& Garment)
{
	const FString Name = MakeHumanGarmentName(Base, Garment);
	if (const TObjectPtr<USkeletalMesh>* Found = GarmentMeshes.Find(Name))
	{
		return *Found;
	}
	USkeletalMesh* Mesh = nullptr;
	if (FPackageName::DoesPackageExist(FString(MakeHumanGarmentFolder) / Name))
	{
		Mesh = LoadObject<USkeletalMesh>(nullptr, *MakeHumanAssetPath(MakeHumanGarmentFolder, Name));
	}
	GarmentMeshes.Add(Name, Mesh);
	return Mesh;
}

void USimPawnSubsystem::SetLooksOverride(colony::Entity Thing, const FSimPawnLooks& Looks)
{
	LooksOverrides.Add(PawnKey(Thing), Looks);
}

void USimPawnSubsystem::SetApparelPreview(colony::Entity Thing, const TArray<FString>& Pieces)
{
	ApparelPreviews.Add(PawnKey(Thing), Pieces);
}

void USimPawnSubsystem::ClearApparelPreview(colony::Entity Thing)
{
	ApparelPreviews.Remove(PawnKey(Thing));
}

ASimPawnActor* USimPawnSubsystem::FindPawn(colony::Entity Thing) const
{
	const USimSubsystem* const Bridge = EventSource.Get();
	if (Bridge && Bridge->IsLookingBeyond() && !bBodiesSwapped)
	{
		return FindBeyond(Bridge->GetViewedTile(), Thing);
	}
	const TObjectPtr<ASimPawnActor>* Found = Pawns.Find(PawnKey(Thing));
	return Found ? Found->Get() : nullptr;
}

ASimPawnActor* USimPawnSubsystem::FindBeyond(int32 Tile, colony::Entity Thing) const
{
	const TMap<uint32, TObjectPtr<ASimPawnActor>>* const Map = BeyondPawns.Maps.Find(Tile);
	const TObjectPtr<ASimPawnActor>* const Found = Map ? Map->Find(PawnKey(Thing)) : nullptr;
	return Found ? Found->Get() : nullptr;
}

int32 USimPawnSubsystem::GetBeyondCount() const
{
	int32 Count = 0;
	for (const TPair<int32, TMap<uint32, TObjectPtr<ASimPawnActor>>>& Map : BeyondPawns.Maps)
	{
		Count += Map.Value.Num();
	}
	return Count;
}

void USimPawnSubsystem::AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector)
{
	USimPawnSubsystem* const This = CastChecked<USimPawnSubsystem>(InThis);
	for (TPair<int32, TMap<uint32, TObjectPtr<ASimPawnActor>>>& Map : This->BeyondPawns.Maps)
	{
		for (TPair<uint32, TObjectPtr<ASimPawnActor>>& Pair : Map.Value)
		{
			Collector.AddReferencedObject(Pair.Value, InThis);
		}
	}
	Super::AddReferencedObjects(InThis, Collector);
}

void USimPawnSubsystem::RemoveAll()
{
	for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Pair : Pawns)
	{
		if (IsValid(Pair.Value))
		{
			Pair.Value->Destroy();
		}
	}
	Pawns.Reset();
	LooksMemos.Reset();
	BeyondPawns.Clear([](TObjectPtr<ASimPawnActor>& Body)
	{
		if (IsValid(Body))
		{
			Body->Destroy();
		}
	});
	BeyondMemos.Maps.Reset();
	DetailCounts = FSimPawnDetailCounts();
}

bool CrowdTiming::SavingsOn()
{
	return GPawnsCrowdSavings.GetValueOnGameThread() != 0;
}

void USimPawnSubsystem::WorkOutLooks(const colony::PawnLooksView& View, const colony::DefDatabase* Defs, bool bRandomPeople, FLooksMemo& Out) const
{
	Out.bRandomPeople = bRandomPeople;
	Out.View = View;
	Out.Looks = MakeLooks(View, Defs);
	// A colonist from the character screen (docs/design/new-game.md): drawn as the creator's MakeHuman person.
	Out.CreatorText = View.creator.empty() ? FString() : FString(UTF8_TO_TCHAR(View.creator.c_str()));
	if (Out.CreatorText.IsEmpty() && bRandomPeople)
	{
		// A person the sim made at random (a raider, a trader, a wanderer; sneed 2026-12-04: the battle showed orange
		// mannequins, so no clothes, armour or bare skin): the creator's random person, seeded from its looks so it
		// is the same person every time it is drawn, after a load too.
		Out.CreatorText = FString::Printf(TEXT("seed=%d;female=%d%s"), RandomPersonSeed(View), View.female ? 1 : 0, View.builds > 0 ? TEXT(";builds=1") : TEXT(""));
	}
	CreatorPeople::FLook Look;
	if (!Out.CreatorText.IsEmpty() && CreatorPeople::Decode(Out.CreatorText, Look))
	{
		// One of the harpy lineage has the harpy's parts, unless her own look says otherwise (the sim makes only women harpies).
		const colony::Def* Lineage = Defs && !Look.Values.Contains(TEXT("harpy")) && View.lineage.valid() ? &Defs->get(View.lineage) : nullptr;
		if (Lineage && Look.bFemale && colony::lineageGeneWith(*Defs, *Lineage, "visual.harpyParts"))
		{
			Look.Values.Add(TEXT("harpy"), 1.0f);
			Out.CreatorText = CreatorPeople::Encode(Look);
		}
		// Wings on a person's own feet, women and men: a Buteos's feathers or a Serpentrix's leather.
		if (const colony::Def* Gene = Lineage ? colony::lineageGeneWith(*Defs, *Lineage, "visual.wings") : nullptr)
		{
			Look.Values.Add(TEXT("harpy"), 1.0f);
			Look.Values.Add(HarpyLegsKey, 0.0f);
			Look.Values.Add(HarpyLeatherKey, Gene->text("visual.wings") == "Leather" ? 1.0f : 0.0f);
			Out.CreatorText = CreatorPeople::Encode(Look);
		}
		// An impid born with wings (colony::lineageSometimesGene): leather ones, unless the look itself says.
		else if (View.wings && !Look.Values.Contains(TEXT("harpy")))
		{
			Look.Values.Add(TEXT("harpy"), 1.0f);
			Look.Values.Add(HarpyLegsKey, 0.0f);
			Look.Values.Add(HarpyLeatherKey, 1.0f);
			Out.CreatorText = CreatorPeople::Encode(Look);
		}
		// The same for an animal kin's lineage, women and men.
		const colony::Def* Kind = Defs && !Look.Values.Contains(TEXT("kin")) && View.lineage.valid() ? &Defs->get(View.lineage) : nullptr;
		if (const colony::Def* Gene = Kind ? colony::lineageGeneWith(*Defs, *Kind, "visual.kin") : nullptr)
		{
			const FString Name = UTF8_TO_TCHAR(Gene->text("visual.kin").c_str());
			// Where a kin has more than one face, its people have them in equal parts.
			TArray<int32, TInlineAllocator<4>> Faces;
			for (int32 Animal = 1; Animal < KinCount; ++Animal)
			{
				if (Name == Kins[KinLike(Animal)].Name)
				{
					Faces.Add(Animal);
				}
			}
			if (!Faces.IsEmpty())
			{
				const uint32 Pick = HashCombine(GetTypeHash(Look.Seed), 0x51acu) % static_cast<uint32>(Faces.Num());
				Look.Values.Add(TEXT("kin"), static_cast<float>(Faces[static_cast<int32>(Pick)]));
				Out.CreatorText = CreatorPeople::Encode(Look);
			}
		}
		// A race's own body (docs/design/races.md "The looks"), said by the lineage itself: the horns it has are on that body. And a
		// cat-strain's ears and tail, said by their gene.
		const colony::Def* Breed = Defs && View.lineage.valid() ? &Defs->get(View.lineage) : nullptr;
		if (const int32 Race = Breed ? RaceByName(UTF8_TO_TCHAR(Breed->text("visual.race").c_str())) : 0; Race > 0)
		{
			Out.Looks.HornLength = 0.0f;
			if (!Look.Values.Contains(TEXT("race")))
			{
				Look.Values.Add(TEXT("race"), static_cast<float>(Race));
				Out.CreatorText = CreatorPeople::Encode(Look);
			}
		}
		if (Breed && !Look.Values.Contains(TEXT("cat")) && colony::lineageGeneWith(*Defs, *Breed, "visual.catParts"))
		{
			Look.Values.Add(TEXT("cat"), 1.0f);
			Out.CreatorText = CreatorPeople::Encode(Look);
		}
		// What the colony's food and work have made of them (docs/design/body-builds.md), on top of their own build.
		if (View.fatNow != 0.0f || View.muscleNow != 0.0f)
		{
			Look.Values.Add(TEXT("fatNow"), View.fatNow);
			Look.Values.Add(TEXT("muscleNow"), View.muscleNow);
			Out.CreatorText = CreatorPeople::Encode(Look);
		}
		Out.Looks = CreatorPeople::LooksFor(Look, Out.Looks);
	}
	else
	{
		Out.CreatorText.Reset();
	}
}

void USimPawnSubsystem::OnCrossed(const FSimCrossing& Crossing)
{
	const USimSubsystem* const Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	// The bodies of the ones who walked over stay as they are, hair, clothes and stride: only their numbers are new. Making a
	// person's body again is the longest single thing a crossing could do (docs/design/joined-world.md).
	// So do the ones who stayed behind: they are the ones seen over the line now, and the ones seen there before are here.
	const colony::Snapshot& Now = Bridge->GetCurrentSnapshot();
	BeyondPawns.Cross(Pawns, Crossing);
	BeyondMemos.Cross(LooksMemos, Crossing);
	for (const TPair<colony::Entity, colony::Entity>& P : Crossing.Pawns)
	{
		if (const TObjectPtr<ASimPawnActor>* const Drawn = Pawns.Find(PawnKey(P.Value)); Drawn && IsValid(*Drawn))
		{
			const colony::ThingView* const View = Now.find(P.Value);
			(*Drawn)->Renumber(P.Value, View ? ApparelKey(Now, *View) : 0);
		}
	}
	LastSim = Bridge->GetSim();
}

void USimPawnSubsystem::OnPassed(const FSimPassing& Passing)
{
	const USimSubsystem* const Bridge = EventSource.Get();
	if (!Bridge || Bridge->GetSim() != LastSim)
	{
		return;
	}
	const int32 Shown = Bridge->GetViewedTile();
	BeyondPawns.Pass(Pawns, Shown, Passing);
	BeyondMemos.Pass(LooksMemos, Shown, Passing);
	const TObjectPtr<ASimPawnActor>* const Here = Passing.ToTile == Shown ? Pawns.Find(PawnKey(Passing.Now)) : nullptr;
	ASimPawnActor* const Body = Here ? Here->Get() : (Passing.ToTile == Shown ? nullptr : FindBeyond(Passing.ToTile, Passing.Now));
	if (IsValid(Body))
	{
		Body->Renumber(Passing.Now, 0);
	}
}

void USimPawnSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (const USimSubsystem* const Teller = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr; Teller && !Teller->IsEventOfViewedMap())
	{
		return;  // the colony's, while another map is drawn
	}
	if (Event.type != colony::EventType::PawnAction)
	{
		return;
	}
	++ActionEvents;
	if (ASimPawnActor* Pawn = FindPawn(Event.thing))
	{
		const int32 Before = Pawn->GetActionsPlayed();
		Pawn->PlayAction(Event.action);
		ActionsStarted += Pawn->GetActionsPlayed() - Before;
	}
}

void USimPawnSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("people");
	RIM_CROWD_SCOPE(PawnTick);
	USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!Bridge || !Bridge->GetSim())
	{
		RemoveAll();
		return;
	}
	// This frame's steps and blend first, if the sim has not ticked yet this frame (the order tickables run in is not set).
	Bridge->AdvanceFrame(DeltaTime);
	// A new sim reuses entity numbers; a new look needs new actors.
	const bool bMetaHumans = GPawnsMetaHumans.GetValueOnGameThread() != 0;
	if (Bridge->GetSim() != LastSim || bMetaHumans != bMetaHumansShown)
	{
		RemoveAll();
		LastSim = Bridge->GetSim();
		bMetaHumansShown = bMetaHumans;
	}
	LoadAssets();
	if (!bAssetsLoaded)
	{
		return;
	}
	if (bMetaHumans && !MetaHumanClass)
	{
		MetaHumanClass = LoadClass<AActor>(nullptr, PawnMetaHumanClassPath);
		if (!MetaHumanClass)
		{
			UE_LOG(LogSimPawns, Error, TEXT("Could not load %s; drawing mannequins"), PawnMetaHumanClassPath);
		}
	}

	DrawShown(*Bridge, DeltaTime);
	// Whoever is over the line, on the joined maps beside this one (docs/design/joined-world.md "Who is over the line").
	const auto Drop = [](TObjectPtr<ASimPawnActor>& Body)
	{
		if (IsValid(Body))
		{
			Body->Destroy();
		}
	};
	BeyondPawns.Trim(*Bridge, Drop);
	BeyondMemos.Trim(*Bridge, [](TUniquePtr<FLooksMemo>&) {});
	for (const int32 Tile : Bridge->GetBeyondTiles())
	{
		const FSimBeyondLook Look(*Bridge, Tile);
		if (!Look.IsOpen())
		{
			continue;
		}
		Swap(Pawns, BeyondPawns.Maps.FindOrAdd(Tile));
		Swap(LooksMemos, BeyondMemos.Maps.FindOrAdd(Tile));
		bBodiesSwapped = true;
		DrawShown(*Bridge, DeltaTime);
		bBodiesSwapped = false;
		Swap(Pawns, BeyondPawns.Maps.FindOrAdd(Tile));
		Swap(LooksMemos, BeyondMemos.Maps.FindOrAdd(Tile));
	}

	FVector Camera = FVector::ZeroVector;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
	{
		Camera = PC->PlayerCameraManager->GetCameraLocation();
	}
	AssignDetail(Camera);
}

void USimPawnSubsystem::DrawShown(USimSubsystem& Source, float DeltaTime)
{
	USimSubsystem* const Bridge = &Source;
	const bool bBeyond = Bridge->IsLookingBeyond();
	const bool bMetaHumans = bMetaHumansShown;
	const colony::Snapshot& Now = Bridge->GetCurrentSnapshot();
	const colony::Snapshot& Before = Bridge->GetPreviousSnapshot();
	const colony::DefDatabase* Defs = Bridge->GetDefs().get();
	USimAnimalSubsystem* Machines = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	// The levels above the one the overseer looks at are cut away (docs/design/levels-draw.md).
	const int32 TopLevel = ULevelsSubsystem::TopShownLevel(GetWorld());
	const ULevelsSubsystem* CutLevels = GetWorld()->GetSubsystem<ULevelsSubsystem>();
	const UColonyHudSubsystem* PregameHud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	const bool bPregame = PregameHud && PregameHud->IsPregameColony();
	if (UBuildingSubsystem* PodBuildings = bBeyond ? nullptr : GetWorld()->GetSubsystem<UBuildingSubsystem>())
	{
		if (bPregame)
		{
			TArray<colony::Entity> Pods;
			for (const colony::ThingView& View : Now.things)
			{
				if (View.inPod && View.pod != colony::kNoEntity)
				{
					Pods.AddUnique(View.pod);
				}
			}
			PodBuildings->SetHiddenThings(Pods);
			bHidingPregamePods = !Pods.IsEmpty();
		}
		else if (bHidingPregamePods)
		{
			// Landed: the opening shot hides the pods itself while they fall; otherwise show them again.
			const UCrashIntroSubsystem* Intro = GetWorld()->GetSubsystem<UCrashIntroSubsystem>();
			if (!Intro || !Intro->IsPlaying())
			{
				PodBuildings->SetHiddenThings({});
			}
			bHidingPregamePods = false;
		}
	}
	TSet<uint32> Seen;
	for (const colony::ThingView& View : Now.things)
	{
		// Animals (life stage 0 to 2) and war machines with their own model are drawn by USimAnimalSubsystem.
		if (View.category != colony::ThingCategory::Pawn || View.lifeStage >= 0)
		{
			continue;
		}
		if (Machines && Defs && View.def.valid() && Machines->DrawsMachine(FName(UTF8_TO_TCHAR(Defs->get(View.def).defName().c_str()))))
		{
			continue;
		}
		if (bBeyond && !Bridge->IsInBeyondSight(View))
		{
			continue;
		}
		const uint32 Key = PawnKey(View.id);
		Seen.Add(Key);
		TObjectPtr<ASimPawnActor>& Pawn = Pawns.FindOrAdd(Key);
		if (!IsValid(Pawn))
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			FVector Location;
			Bridge->GetBlendedLocation(View.id, Location);
			Pawn = GetWorld()->SpawnActor<ASimPawnActor>(Location, FRotator::ZeroRotator, Params);
			const double MetresPerStep = Defs && View.def.valid() ? Defs->get(View.def).number("stats.moveSpeed", 0.0) : 0.0;
			const float Cruise = MetresPerStep > 0.0 ? static_cast<float>(MetresPerStep * colony::kStepsPerRealSecondAt1x * 100.0) : 400.0f;
			Pawn->Setup(*this, View.id, Cruise, bMetaHumans);
		}
		{
			RIM_CROWD_SCOPE(PawnMove);
			Pawn->UpdateFromSim(*Bridge, View, Before.find(View.id), Rim3DSlowTime::BodySeconds(GetWorld(), View.id, DeltaTime), Bridge->GetSpeed());
		}
		// A colonist in its landing pod is hidden until the hatch has blown (then it is seen inside, and walks out).
		const colony::ThingView* PodView = View.inPod ? Now.find(View.pod) : nullptr;
		// The character screen (before landing) shows them on the spot, pods or not.
		// Nor somebody upstairs of the building that is open to look into.
		const bool bOverOpen = CutLevels && CutLevels->HasOpened() && Bridge->GetSim() &&
			CutLevels->IsOpened(FMath::FloorToInt32(View.y) * Bridge->GetSim()->map().width() + FMath::FloorToInt32(View.x), View.level);
		Pawn->SetCutAway(!ULevelsSubsystem::IsLevelUnderCut(View.level, TopLevel) || bOverOpen || (View.inPod && !bPregame && (!PodView || !PodView->opened)));
		if (const FSimPawnLooks* Override = bBeyond ? nullptr : LooksOverrides.Find(PawnKey(View.id)))
		{
			Pawn->ApplyLooks(*this, *Override);
		}
		else if (View.looks >= 0 && View.looks < static_cast<int32>(Now.looks.size()))
		{
			RIM_CROWD_SCOPE(PawnLooks);
			const colony::PawnLooksView& LooksView = Now.looks[static_cast<size_t>(View.looks)];
			const bool bRandomPeople = GPawnsRandomPeople.GetValueOnGameThread() != 0;
			TUniquePtr<FLooksMemo>& Kept = LooksMemos.FindOrAdd(Key);
			const bool bNew = !Kept.IsValid();
			if (bNew)
			{
				Kept = MakeUnique<FLooksMemo>();
			}
			FLooksMemo& Memo = *Kept;
			if (bNew || !CrowdTiming::SavingsOn() || Memo.bRandomPeople != bRandomPeople || !(Memo.View == LooksView))
			{
				WorkOutLooks(LooksView, Defs, bRandomPeople, Memo);
			}
			// Both only compare when nothing changed; the creator look is tried again until its body is there to take it.
			Pawn->ApplyLooks(*this, Memo.Looks);
			if (!Memo.CreatorText.IsEmpty())
			{
				Pawn->ApplyCreatorLook(Memo.CreatorText);
			}
		}
		// Worn clothes (U16): rebuilt only when what is worn, or how torn it is, changed.
		if (const TArray<FString>* Preview = bBeyond ? nullptr : ApparelPreviews.Find(PawnKey(View.id)); Preview && Defs)
		{
			// The character screen's "clothes on": made-up pieces in a snapshot of their own, so they take exactly the
			// path real clothes take (MakeApparel), keyed apart from anything the pawn really wears.
			colony::Snapshot Dressed;
			colony::ThingView Shown = View;
			Shown.firstApparel = 0;
			Shown.apparelCount = 0;
			Shown.hideGear = false;
			for (int32 P = 0; P < Preview->Num(); ++P)
			{
				FString DefName;
				FString StuffName;
				if (!(*Preview)[P].Split(TEXT(":"), &DefName, &StuffName))
				{
					DefName = (*Preview)[P];
				}
				colony::ApparelView Piece;
				Piece.item = static_cast<colony::Entity>(0x7FFF0000u + static_cast<uint32>(P));
				Piece.def = Defs->idOf("Things", TCHAR_TO_UTF8(*DefName));
				Piece.stuff = StuffName.IsEmpty() ? colony::DefId{} : Defs->idOf("Things", TCHAR_TO_UTF8(*StuffName));
				if (Piece.def.valid())
				{
					Dressed.apparel.push_back(Piece);
					++Shown.apparelCount;
				}
			}
			const uint64 PreviewKey = ApparelKey(Dressed, Shown) ^ 0x5052455649455721ULL;
			if (!Pawn->HasApparel() || Pawn->GetApparelKey() != PreviewKey)
			{
				Pawn->ApplyApparel(*this, MakeApparel(Dressed, Shown, Defs), PreviewKey);
			}
		}
		else
		{
			const uint64 WornKey = ApparelKey(Now, View);
			if (!Pawn->HasApparel() || Pawn->GetApparelKey() != WornKey)
			{
				Pawn->ApplyApparel(*this, MakeApparel(Now, View, Defs), WornKey);
			}
		}
		{
			RIM_CROWD_SCOPE(PawnGarments);
			Pawn->SyncGarmentMorphs();
			Pawn->UpdateGarmentBends();
		}
	}
	for (auto It = Pawns.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			if (IsValid(It.Value()))
			{
				It.Value()->Destroy();
			}
			LooksMemos.Remove(It.Key());
			It.RemoveCurrent();
		}
	}
}

void USimPawnSubsystem::AssignDetail(const FVector& CameraLocation)
{
	TArray<TPair<double, ASimPawnActor*>> ByDistance;
	ByDistance.Reserve(Pawns.Num());
	for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Pair : Pawns)
	{
		ByDistance.Emplace(FVector::DistSquared(Pair.Value->GetActorLocation(), CameraLocation), Pair.Value.Get());
	}
	for (const TPair<int32, TMap<uint32, TObjectPtr<ASimPawnActor>>>& Map : BeyondPawns.Maps)
	{
		for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Pair : Map.Value)
		{
			if (IsValid(Pair.Value))
			{
				ByDistance.Emplace(FVector::DistSquared(Pair.Value->GetActorLocation(), CameraLocation), Pair.Value.Get());
			}
		}
	}
	ByDistance.Sort([](const TPair<double, ASimPawnActor*>& A, const TPair<double, ASimPawnActor*>& B)
	{
		return A.Key < B.Key;
	});

	const int32 FullCount = FMath::Max(0, GPawnsFullDetail.GetValueOnGameThread());
	const double Near = FMath::Square(GPawnsNearDistance.GetValueOnGameThread() * 100.0);
	const bool bShow = GPawnsShowDetail.GetValueOnGameThread() != 0;
	const int32 BigCrowd = GPawnsBigCrowd.GetValueOnGameThread();
	const bool bBigCrowd = BigCrowd > 0 && ByDistance.Num() >= BigCrowd;
	const float FarBodyInterval = bBigCrowd || GPawnsFarBodies.GetValueOnGameThread() != 0 ? PawnFarTickInterval : 0.0f;
	DetailCounts = FSimPawnDetailCounts();
	for (int32 i = 0; i < ByDistance.Num(); ++i)
	{
		ASimPawnActor* Pawn = ByDistance[i].Value;
		FColor Mark;
		if (i < FullCount)
		{
			Pawn->SetDetail(ESimPawnDetail::Full, 0.0f);
			++DetailCounts.Full;
			Mark = FColor::Green;
		}
		else if (ByDistance[i].Key < Near)
		{
			Pawn->SetDetail(ESimPawnDetail::Simple, PawnNearTickInterval);
			++DetailCounts.Near;
			Mark = FColor::Yellow;
		}
		else
		{
			// Wings beat too wide a way for 8 poses a second.
			Pawn->SetDetail(ESimPawnDetail::Simple, PawnFarTickInterval, Pawn->GetFlightWeight() > 0.0f ? 0.0f : FarBodyInterval);
			++DetailCounts.Far;
			Mark = FColor::Red;
		}
		// Out a little later than back in, so that nobody at the edge goes in and out all the time.
		Pawn->SetInRays(!bBigCrowd || i < FullCount || ByDistance[i].Key < Near * (Pawn->IsInRays() ? 1.3 : 1.0));
		if (bShow)
		{
			DrawDebugPoint(GetWorld(), Pawn->GetActorLocation() + FVector(0.0, 0.0, 220.0), 12.0f, Mark);
		}
	}
}
