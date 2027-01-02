// Not a check: `creator` (tools/play-creator.bat) is the live character creator (docs/design/makehuman.md, "Character
// creator"): colonists on the MakeHuman creator bases standing in a row with the graphics up, and a panel that changes
// the picked one as you drag: gender (which base), kind (baseline, imp, orcoid), body sliders, pubic hair and skin
// (morph targets on its mesh, its height and skin colour). They can walk back and forth to show the jiggle and the tail.
#include "SmokeTest.h"

#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Animation/AnimSequence.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include "Misc/Parse.h"

#include "CreatorPeople.h"
#include "CreatorWeapons.h"
#include "HarpyArt.h"
#include "KinArt.h"
#include "LifelikePeople.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnExpressions.h"
#include "PawnFaceMocap.h"
#include "PawnLooks.h"
#include "PawnSubsystem.h"
#include "RaceArt.h"
#include "MakeHumanArt.h"
#include "MetaHumanEyes.h"
#include "PawnEyes.h"
#include "SoftContactSubsystem.h"
#include "StrandHair.h"
#include "GroomComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "SimSubsystem.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/BodyBuild.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Plants.h"
#include "ColonySim/RealFaces.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <imgui.h>
#include <vector>

namespace
{
	enum class ECreatorKind : int32 { Baseline, Imp, Orcoid, Beast, Drow, Harpy, Panther, Wolf, Delver, Ashborn, Warbred, Frostkin, Serpentrix, Buteos };
	// Drow skin: a range of its own, from a light ash violet through slate and midnight purple to obsidian (the slider
	// picks along it).
	const FLinearColor CreatorDrowSkins[] = {FLinearColor(0.47f, 0.43f, 0.52f), FLinearColor(0.34f, 0.30f, 0.40f), FLinearColor(0.25f, 0.20f, 0.32f),
		FLinearColor(0.17f, 0.13f, 0.24f), FLinearColor(0.11f, 0.10f, 0.15f), FLinearColor(0.07f, 0.065f, 0.08f)};

	// Jewellery (mh_common.add_jewellery): each piece a mesh on the bases with a material slot Jewel_<key>.
	struct FCreatorJewel
	{
		const char* Label;
		const TCHAR* Keys[2];
	};
	const FCreatorJewel CreatorJewels[] = {
		{"Lobe hoops", {TEXT("Jewel_EarringL"), TEXT("Jewel_EarringR")}}, {"Lobe studs", {TEXT("Jewel_EarStudL"), TEXT("Jewel_EarStudR")}},
		{"Ear dangles", {TEXT("Jewel_EarDangleL"), TEXT("Jewel_EarDangleR")}}, {"Helix rings", {TEXT("Jewel_HelixL"), TEXT("Jewel_HelixR")}},
		{"Tragus studs", {TEXT("Jewel_TragusL"), TEXT("Jewel_TragusR")}}, {"Industrial bars", {TEXT("Jewel_IndustrialL"), TEXT("Jewel_IndustrialR")}},
		{"Nose ring", {TEXT("Jewel_NoseRing"), nullptr}},
		{"Nipple piercings", {TEXT("Jewel_NippleL"), TEXT("Jewel_NippleR")}}, {"Navel ring", {TEXT("Jewel_Navel"), nullptr}},
		{"Navel gem", {TEXT("Jewel_NavelGem"), nullptr}}, {"Navel dangle", {TEXT("Jewel_NavelDangle"), nullptr}},
		{"Genital piercing", {TEXT("Jewel_Genital"), nullptr}}, {"Finger ring", {TEXT("Jewel_Ring"), nullptr}},
		{"Necklace", {TEXT("Jewel_Necklace"), nullptr}}, {"Collar", {TEXT("Jewel_Collar"), nullptr}},
		{"Wrist cuffs", {TEXT("Jewel_CuffL"), TEXT("Jewel_CuffR")}}, {"Ankle shackles", {TEXT("Jewel_ShackleL"), TEXT("Jewel_ShackleR")}}};
	constexpr int32 CreatorJewelCount = UE_ARRAY_COUNT(CreatorJewels);
	constexpr int32 CreatorEarJewels = 6;  // the first six are in the ears (none on the cat kind: no human ears)
	const char* const CreatorMetalNames[] = {"Gold", "Silver", "Steel", "Iron", "Copper", "Black"};
	const FLinearColor CreatorMetalColours[] = {FLinearColor(1.0f, 0.77f, 0.34f), FLinearColor(0.95f, 0.93f, 0.88f), FLinearColor(0.56f, 0.57f, 0.58f),
		FLinearColor(0.33f, 0.32f, 0.31f), FLinearColor(0.95f, 0.64f, 0.54f), FLinearColor(0.04f, 0.04f, 0.04f)};

	// Markings (tools/makehuman/markings.py): the atlas's 16 designs, the kind of mark each makes (0 tattoo ink, 1 scar,
	// 2 brand, 3 paint), and where they go (areas.json beside each base, from mh_export.py).
	const char* const CreatorMarkNames[16] = {"Tribal band", "Tribal flame", "Mandala", "Star", "Script", "Spiral", "Runes", "Dot ring",
		"Scar: slash", "Scar: claws", "Scar: burn", "Scar: stitched", "Brand", "Paint: stripes", "Paint: dots", "Paint: hand"};
	int32 CreatorMarkKind(int32 Design) { return Design < 8 ? 0 : (Design < 12 ? 1 : (Design == 12 ? 2 : 3)); }
	struct FCreatorMark
	{
		bool bOn = false;
		int32 Design = 0;
		FString Area = TEXT("UpperArmL");
		float Size = 12.0f;        // cm across
		float Angle = 0.0f;        // degrees
		float Opacity = 0.9f;
		float Colour[3] = {0.08f, 0.10f, 0.14f};  // ink; paint colour for paint
	};
	struct FCreatorArea
	{
		float U = 0.5f, V = 0.5f, Angle = 0.0f, Scale = 1.0f, ScaleAcross = 1.0f;
	};
	/** The marking areas of a base (areas.json), read once. */
	const TMap<FString, FCreatorArea>& CreatorAreas(const FString& Base)
	{
		static TMap<FString, TMap<FString, FCreatorArea>> Cache;
		if (const TMap<FString, FCreatorArea>* Found = Cache.Find(Base))
		{
			return *Found;
		}
		TMap<FString, FCreatorArea>& Areas = Cache.Add(Base);
		FString Text;
		TSharedPtr<FJsonObject> Json;
		if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectSavedDir() / TEXT("MakeHuman") / Base / TEXT("areas.json"))) &&
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) && Json)
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : Json->Values)
			{
				const TSharedPtr<FJsonObject> A = Entry.Value->AsObject();
				FCreatorArea Area;
				Area.U = A->GetNumberField(TEXT("u"));
				Area.V = A->GetNumberField(TEXT("v"));
				Area.Angle = A->GetNumberField(TEXT("angle"));
				Area.Scale = A->GetNumberField(TEXT("scale"));
				Area.ScaleAcross = A->HasField(TEXT("scale_across")) ? A->GetNumberField(TEXT("scale_across")) : Area.Scale;
				Areas.Add(Entry.Key, Area);
			}
		}
		return Areas;
	}

	// Scalp hair styles (sneed 2026-11-30: 50 of them, "gendered hair styles too so dont give men womens hair styles etc
	// vice versa ... some are shared, eg bald afro"). Near the camera each is strand hair (assets/hair_grooms.json "creator"
	// maps the label to its groom: grown on our heads, or a MetaHuman Creator groom moved onto them); further off the
	// base's own hair mesh that looks most like it (MPFB hairs, creator.json "hairs", found by material slot name): Wigs
	// lists them best first, separated by |, and the first the base has is drawn. Keep the order: a look stores the index.
	enum class ECreatorHairWear : uint8
	{
		Both,
		Women,
		Men
	};
	struct FCreatorHairStyle
	{
		const char* Label;
		const TCHAR* Wigs;  // nullptr: bald
		ECreatorHairWear Wear;
		float Common;       // how often a random person has it (among the styles of their sex)
	};
	const FCreatorHairStyle CreatorHairStyles[] = {
		{"Bald", nullptr, ECreatorHairWear::Both, 0.4f},
		{"Long", TEXT("long01"), ECreatorHairWear::Both, 3.0f},
		{"Bob", TEXT("bob02|long01"), ECreatorHairWear::Women, 2.0f},
		{"Ponytail", TEXT("ponytail01|long01"), ECreatorHairWear::Both, 2.0f},
		{"Braid", TEXT("braid01|ponytail01|long01"), ECreatorHairWear::Women, 1.5f},
		{"Short", TEXT("short02|short04"), ECreatorHairWear::Both, 3.0f},
		{"Crop", TEXT("short04|short02"), ECreatorHairWear::Both, 2.0f},
		{"Messy", TEXT("short_messy|short02"), ECreatorHairWear::Men, 2.0f},
		{"Afro", TEXT("afro"), ECreatorHairWear::Both, 1.0f},
		{"Wavy", TEXT("long01"), ECreatorHairWear::Women, 2.0f},
		{"Natural curls", TEXT("long01"), ECreatorHairWear::Women, 1.0f},
		{"Shoulder waves", TEXT("bob02|long01"), ECreatorHairWear::Women, 1.5f},
		// The MetaHuman Creator's grooms (assets/metahuman_hair.json).
		{"Long fine", TEXT("long01"), ECreatorHairWear::Women, 1.5f},
		{"Long with bangs", TEXT("long01"), ECreatorHairWear::Women, 1.0f},
		{"Long clumped", TEXT("long01"), ECreatorHairWear::Women, 0.7f},
		{"Long afro curls", TEXT("afro|long01"), ECreatorHairWear::Both, 0.6f},
		{"Bob with bangs", TEXT("bob02|short02"), ECreatorHairWear::Women, 1.0f},
		{"Curly bob", TEXT("bob02|short02"), ECreatorHairWear::Women, 1.0f},
		{"Messy bob", TEXT("bob02|short02"), ECreatorHairWear::Women, 1.0f},
		{"Slick bob", TEXT("bob02|short02"), ECreatorHairWear::Women, 0.6f},
		{"Straight bob", TEXT("bob02|short02"), ECreatorHairWear::Women, 1.0f},
		{"Layered bob", TEXT("bob02|short02"), ECreatorHairWear::Women, 1.0f},
		{"Layered", TEXT("bob02|long01"), ECreatorHairWear::Women, 1.0f},
		{"Side fringe", TEXT("short02|short04"), ECreatorHairWear::Both, 1.0f},
		{"Twisted braids", TEXT("braid01|long01"), ECreatorHairWear::Women, 0.6f},
		{"Faux hawk", TEXT("short04|short02"), ECreatorHairWear::Men, 0.6f},
		{"Mohawk", TEXT("short04|short02"), ECreatorHairWear::Men, 0.3f},
		{"360 waves", TEXT("short04|short02"), ECreatorHairWear::Men, 0.6f},
		{"Afro fade", TEXT("afro|short04"), ECreatorHairWear::Men, 0.6f},
		{"Balding", TEXT("short04|short02"), ECreatorHairWear::Men, 0.5f},
		{"Brush cut", TEXT("short04|short02"), ECreatorHairWear::Men, 1.0f},
		{"Buzz cut", TEXT("short04|short02"), ECreatorHairWear::Both, 1.0f},
		{"Casual", TEXT("short02|short04"), ECreatorHairWear::Men, 1.5f},
		{"Clean cut", TEXT("short04|short02"), ECreatorHairWear::Men, 1.5f},
		{"Coils", TEXT("afro|short02"), ECreatorHairWear::Both, 0.7f},
		{"Coil buzz", TEXT("short04|short02"), ECreatorHairWear::Men, 0.6f},
		{"Cornrows", TEXT("short02|short04"), ECreatorHairWear::Both, 0.5f},
		{"Curly fade", TEXT("short04|short02"), ECreatorHairWear::Men, 0.7f},
		{"Thinning", TEXT("short04|short02"), ECreatorHairWear::Men, 0.4f},
		{"Low ponytail", TEXT("ponytail01|long01"), ECreatorHairWear::Both, 1.0f},
		{"Tousled", TEXT("short_messy|short02"), ECreatorHairWear::Both, 1.0f},
		{"Pixie", TEXT("short02"), ECreatorHairWear::Women, 1.0f},
		{"Pulled back", TEXT("ponytail01|short02"), ECreatorHairWear::Women, 1.0f},
		{"Receding", TEXT("short_messy|short04|short02"), ECreatorHairWear::Men, 0.5f},
		{"Short fringe", TEXT("short04|short02"), ECreatorHairWear::Men, 1.0f},
		{"Slicked back", TEXT("short04|short02"), ECreatorHairWear::Men, 0.8f},
		{"Swept up", TEXT("short02"), ECreatorHairWear::Women, 0.8f},
		{"Updo", TEXT("short02|ponytail01"), ECreatorHairWear::Women, 0.8f},
		{"Braided updo", TEXT("braid01|short02"), ECreatorHairWear::Women, 0.6f},
		{"Buns", TEXT("short02|ponytail01"), ECreatorHairWear::Women, 0.6f},
		// Twin tails (sneed 2026-12-08: "add pigtails / twin tails hair style for women"), grown by grow_hair.py.
		{"Pigtails", TEXT("ponytail01|long01"), ECreatorHairWear::Women, 0.6f},
		// The orcoids' own (assets/hair_own.json): theirs by data/defs/Rules/RaceFaces.json "hair", anybody's to pick, nobody else's by chance.
		{"Topknot", TEXT("ponytail01|short04"), ECreatorHairWear::Men, 0.0f},
		{"Crest", TEXT("short04|short02"), ECreatorHairWear::Men, 0.0f},
		{"Heavy braids", TEXT("braid01|long01"), ECreatorHairWear::Women, 0.0f},
		{"Tousled crop", TEXT("short02"), ECreatorHairWear::Women, 0.0f},
		{"Crown braids", TEXT("braid01|ponytail01"), ECreatorHairWear::Women, 0.0f},
		{"Tight curls", TEXT("short02|afro"), ECreatorHairWear::Women, 0.0f},
		{"Long sweep", TEXT("long01"), ECreatorHairWear::Women, 0.0f},
	};
	constexpr int32 CreatorHairStyleCount = UE_ARRAY_COUNT(CreatorHairStyles);
	// Every hair mesh any style draws far off.
	const TCHAR* const CreatorWigKeys[] = {TEXT("long01"), TEXT("bob02"), TEXT("ponytail01"), TEXT("braid01"), TEXT("short02"), TEXT("short04"),
		TEXT("short_messy"), TEXT("afro")};
	bool CreatorIsHairSlot(const FString& Slot)
	{
		for (const TCHAR* Key : CreatorWigKeys)
		{
			if (Slot.Contains(Key))
			{
				return true;
			}
		}
		return false;
	}
	bool CreatorHairFits(const FCreatorHairStyle& Style, bool bFemale)
	{
		return Style.Wear == ECreatorHairWear::Both || (Style.Wear == ECreatorHairWear::Women) == bFemale;
	}
	/** The hair mesh a style draws far off on a base with these slots: its first wig the base has (empty: none, or bald). */
	FString CreatorHairWig(const FCreatorHairStyle& Style, const TArray<FName>& Slots)
	{
		if (!Style.Wigs)
		{
			return FString();
		}
		TArray<FString> Keys;
		FString(Style.Wigs).ParseIntoArray(Keys, TEXT("|"));
		for (const FString& Key : Keys)
		{
			for (const FName& Slot : Slots)
			{
				if (Slot.ToString().Contains(Key))
				{
					return Key;
				}
			}
		}
		return FString();
	}
	/** A random style for a person of this sex, by how common each is. */
	int32 CreatorRandomHair(FRandomStream& R, bool bFemale)
	{
		float Total = 0.0f;
		for (const FCreatorHairStyle& Style : CreatorHairStyles)
		{
			Total += CreatorHairFits(Style, bFemale) ? Style.Common : 0.0f;
		}
		float Pick = R.FRand() * Total;
		for (int32 h = 0; h < CreatorHairStyleCount; ++h)
		{
			if (CreatorHairFits(CreatorHairStyles[h], bFemale))
			{
				Pick -= CreatorHairStyles[h].Common;
				if (Pick <= 0.0f)
				{
					return h;
				}
			}
		}
		return bFemale ? 1 : 5;
	}

	// The face: MakeHuman's 34 expression units, each a morph Face_<unit> on the creator bases (mh_creator.py), and
	// expressions made of them (unit index, weight).
	constexpr int32 CreatorUnitCount = 34;
	const TCHAR* const CreatorUnits[CreatorUnitCount] = {TEXT("EyeLeftClosure"), TEXT("EyeLeftOpenedUp"), TEXT("EyeLeftSlit"), TEXT("EyeRightClosure"), TEXT("EyeRightOpenedUp"), TEXT("EyeRightSlit"), TEXT("EyebrowsLeftDown"), TEXT("EyebrowsLeftExternUp"), TEXT("EyebrowsLeftInnerUp"), TEXT("EyebrowsLeftUp"), TEXT("EyebrowsRightDown"), TEXT("EyebrowsRightExternUp"), TEXT("EyebrowsRightInnerUp"), TEXT("EyebrowsRightUp"), TEXT("MouthCompression"), TEXT("MouthCornerPuller"), TEXT("MouthDepression"), TEXT("MouthDepressionRetraction"), TEXT("MouthElevation"), TEXT("MouthEversion"), TEXT("MouthOpen"), TEXT("MouthParling"), TEXT("MouthPartLater"), TEXT("MouthProtusion"), TEXT("MouthPursing"), TEXT("MouthRetraction"), TEXT("MouthUpwardRetraction"), TEXT("NeckPlatysma"), TEXT("NoseCompression"), TEXT("NoseDepression"), TEXT("NoseLeftDilatation"), TEXT("NoseLeftElevation"), TEXT("NoseRightDilatation"), TEXT("NoseRightElevation")};
	struct FCreatorExpression
	{
		const char* Name;
		TArray<TPair<int32, float>> Units;
	};
	const FCreatorExpression CreatorExpressions[] = {
		{"Neutral", {}},
		{"Smile", {{15, 0.80f}, {18, 0.20f}, {2, 0.25f}, {5, 0.25f}, {31, 0.10f}, {33, 0.10f}}},
		// A natural smile showing the teeth (sneed): the corners up, the upper lip lifted off the teeth, the lips a little
		// apart and the mouth 10 to 15% wider, the eyes narrowing with it.
		{"Smile (teeth)", {{15, 0.85f}, {26, 0.35f}, {20, 0.12f}, {25, 0.15f}, {2, 0.30f}, {5, 0.30f}}},
		{"Grin", {{15, 0.95f}, {26, 0.25f}, {20, 0.15f}, {25, 0.28f}, {2, 0.40f}, {5, 0.40f}}},
		{"Frown", {{16, 0.60f}, {6, 0.70f}, {10, 0.70f}, {28, 0.30f}}},
		{"Sad", {{16, 0.55f}, {8, 0.65f}, {12, 0.65f}, {6, 0.15f}, {10, 0.15f}, {2, 0.20f}, {5, 0.20f}, {19, 0.15f}}},
		{"Angry", {{6, 0.60f}, {10, 0.60f}, {31, 0.30f}, {33, 0.30f}, {14, 0.30f}, {25, 0.15f}, {2, 0.15f}, {5, 0.15f}}},
		{"Surprised", {{9, 0.80f}, {13, 0.80f}, {8, 0.20f}, {12, 0.20f}, {1, 0.70f}, {4, 0.70f}, {20, 0.45f}}},
		{"Afraid", {{8, 0.80f}, {12, 0.80f}, {9, 0.40f}, {13, 0.40f}, {1, 0.80f}, {4, 0.80f}, {25, 0.50f}, {20, 0.25f}, {27, 0.60f}}},
		{"Disgusted", {{31, 0.70f}, {33, 0.70f}, {26, 0.35f}, {16, 0.25f}, {6, 0.40f}, {10, 0.40f}, {2, 0.30f}, {5, 0.30f}}},
		// Pain: eyes squeezed, brows drawn down and in with the inner ends raised, teeth clenched behind lips pulled
		// back and a little apart, the neck tight.
		{"In pain", {{0, 0.65f}, {3, 0.65f}, {6, 0.55f}, {10, 0.55f}, {8, 0.40f}, {12, 0.40f}, {28, 0.35f}, {25, 0.55f}, {16, 0.30f}, {20, 0.12f}, {27, 0.45f}, {31, 0.25f}, {33, 0.25f}}},
		// Pout: the lower lip pushed out, the corners down a little, the brows' inner ends up.
		{"Pout", {{19, 0.60f}, {16, 0.35f}, {23, 0.20f}, {8, 0.30f}, {12, 0.30f}}},
		// Lips rounded and pushed forward (sipping, sucking, whistling): what "pout" was.
		{"Sip", {{24, 0.80f}, {23, 0.60f}}},
		{"Asleep", {{0, 1.00f}, {3, 1.00f}, {20, 0.05f}}},
		// More (sneed 2026-12-08: "add more emotions"); ARKit versions in PawnExpressions.h by the same names.
		{"Laugh", {{15, 1.00f}, {20, 0.45f}, {26, 0.40f}, {2, 0.50f}, {5, 0.50f}, {8, 0.20f}, {12, 0.20f}}},
		{"Smirk", {{15, 0.40f}, {2, 0.15f}, {11, 0.20f}}},
		{"Contempt", {{15, 0.25f}, {14, 0.25f}, {33, 0.15f}, {2, 0.15f}, {5, 0.15f}}},
		{"Wink", {{0, 1.00f}, {15, 0.50f}, {2, 0.20f}}},
		{"Kiss", {{24, 0.90f}, {23, 0.50f}, {0, 0.55f}, {3, 0.55f}}},
		{"Confused", {{6, 0.50f}, {11, 0.50f}, {12, 0.30f}, {14, 0.20f}}},
		{"Suspicious", {{2, 0.60f}, {5, 0.60f}, {6, 0.35f}, {10, 0.35f}, {14, 0.30f}}},
		{"Bored", {{0, 0.35f}, {3, 0.35f}, {16, 0.15f}}},
		{"Tired", {{0, 0.50f}, {3, 0.50f}, {8, 0.30f}, {12, 0.30f}, {16, 0.15f}}},
		{"Determined", {{6, 0.45f}, {10, 0.45f}, {2, 0.30f}, {5, 0.30f}, {14, 0.50f}}},
		{"Shocked", {{9, 1.00f}, {13, 1.00f}, {1, 1.00f}, {4, 1.00f}, {20, 0.70f}}},
		{"Flirty", {{15, 0.50f}, {2, 0.30f}, {5, 0.30f}, {7, 0.20f}, {11, 0.20f}}},
		{"Crying", {{8, 0.90f}, {12, 0.90f}, {16, 0.70f}, {25, 0.30f}, {2, 0.50f}, {5, 0.50f}, {20, 0.15f}}},
	};
	// The facial capture's emotions (assets/face_mocap/clips.json), for the Face tab's test; 0 is off.
	const char* const CreatorLiveEmotions[] = {"off", "neutral", "happiness", "anger", "sadness", "contempt", "surprise", "fear", "disgust"};
	enum { CreatorUnitEyeLeftClosure = 0, CreatorUnitEyeRightClosure = 3,
		CreatorUnitMouthOpen = 20, CreatorUnitMouthPursing = 24 };
	const char* const CreatorKindNames[] = {"Baseline", "Imp", "Orcoid", "Beast-Strain (cat)", "Drow", "Harpy (women)", "Panther-kin", "Wolf-kin", "Delver", "Ashborn", "Warbred", "Frostkin", "Serpentrix", "Buteos (women)"};

	/**
	 * Face and body variety (sneed 2026-11-25, widened 2026-11-26: "all the diversity of body faces types etc so we have
	 * heaps"): the shape of a face and body, apart from expression, age, weight and muscle. Each slider (-1 .. 1) is a
	 * pair of morphs Shape<Part>Lo / Shape<Part>Hi on the creator bases, made from MakeHuman's own modelling targets
	 * (tools/makehuman/creator.json). They add on the mesh like every other slider, so the expression units, blinking,
	 * talking and the fight faces all work on any face, the strand hair follows any head (grow_hair.py measures each), the
	 * clothes follow the body ones (mh_garments.py builds every body morph), and every random person gets a face and build
	 * of their own (CreatorRandomize), leaning to their ethnicity's (CreatorEthnicities). Key is the look's value name
	 * (CreatorPeople::FLook). New entries go at the end: a look keeps its values by key, a person's seed draws in order.
	 */
	struct FCreatorFaceShape
	{
		const TCHAR* Key;
		const TCHAR* Morph;
		const char* Label;
		bool bBody;     // a body slider (the creator shows them under "Build")
		float Spread;   // how far random people spread round their ethnicity's average (one die's worth)
	};
	const FCreatorFaceShape CreatorFaceShapes[] = {
		{TEXT("faceHeadWidth"), TEXT("ShapeHeadWidth"), "Narrow to wide head", false, 0.38f},
		{TEXT("faceJaw"), TEXT("ShapeJaw"), "Soft to strong jaw", false, 0.38f},
		{TEXT("faceChin"), TEXT("ShapeChin"), "Chin back to forward", false, 0.38f},
		{TEXT("faceCheekbones"), TEXT("ShapeCheekbones"), "Low to high cheekbones", false, 0.38f},
		{TEXT("faceEyeSize"), TEXT("ShapeEyeSize"), "Small to large eyes", false, 0.38f},
		{TEXT("faceEyeSpacing"), TEXT("ShapeEyeSpacing"), "Close to wide-set eyes", false, 0.38f},
		{TEXT("faceBrow"), TEXT("ShapeBrow"), "Low to high brows", false, 0.38f},
		{TEXT("faceNoseLength"), TEXT("ShapeNoseLength"), "Short to long nose", false, 0.38f},
		{TEXT("faceNoseWidth"), TEXT("ShapeNoseWidth"), "Narrow to wide nose", false, 0.38f},
		{TEXT("faceNoseBridge"), TEXT("ShapeNoseBridge"), "Scooped to humped nose", false, 0.38f},
		{TEXT("faceMouthWidth"), TEXT("ShapeMouthWidth"), "Narrow to wide mouth", false, 0.38f},
		{TEXT("faceLips"), TEXT("ShapeLips"), "Thin to full lips", false, 0.38f},
		// 2026-11-26: more of the face.
		{TEXT("faceHeadHeight"), TEXT("ShapeHeadHeight"), "Short to long face", false, 0.34f},
		{TEXT("faceForehead"), TEXT("ShapeForehead"), "Low to high forehead", false, 0.34f},
		{TEXT("faceBrowRidge"), TEXT("ShapeBrowRidge"), "Smooth to heavy brow ridge", false, 0.30f},
		{TEXT("faceEyeTilt"), TEXT("ShapeEyeTilt"), "Eyes tilt down to up", false, 0.30f},
		{TEXT("faceEyelid"), TEXT("ShapeEyelid"), "Open to hooded eyelids", false, 0.30f},
		{TEXT("faceEyeDepth"), TEXT("ShapeEyeDepth"), "Prominent to deep-set eyes", false, 0.30f},
		{TEXT("faceNoseTip"), TEXT("ShapeNoseTip"), "Nose tip down to up", false, 0.34f},
		{TEXT("faceNoseDepth"), TEXT("ShapeNoseDepth"), "Flat to prominent nose", false, 0.34f},
		{TEXT("faceNostrils"), TEXT("ShapeNostrils"), "Narrow to flared nostrils", false, 0.34f},
		{TEXT("faceCheeks"), TEXT("ShapeCheeks"), "Hollow to full cheeks", false, 0.34f},
		{TEXT("faceJawJut"), TEXT("ShapeJawJut"), "Jaw back to forward", false, 0.28f},
		{TEXT("faceEars"), TEXT("ShapeEars"), "Small to large ears", false, 0.34f},
		{TEXT("faceEarsOut"), TEXT("ShapeEarsOut"), "Flat to sticking-out ears", false, 0.30f},
		// The build, beyond height, weight and muscle (no slider moves a joint: the skeleton is fitted to the base).
		{TEXT("bodyNeck"), TEXT("ShapeNeck"), "Thin to thick neck", true, 0.30f},
		{TEXT("bodyShoulders"), TEXT("ShapeShoulders"), "Narrow to broad shoulders", true, 0.30f},
		{TEXT("bodyChest"), TEXT("ShapeChest"), "Flat to deep chest", true, 0.28f},
		{TEXT("bodyWaist"), TEXT("ShapeWaist"), "Narrow to thick waist", true, 0.30f},
		{TEXT("bodyHips"), TEXT("ShapeHips"), "Narrow to wide hips", true, 0.32f},
		{TEXT("bodyBelly"), TEXT("ShapeBelly"), "Flat to round belly", true, 0.26f},
		{TEXT("bodyButt"), TEXT("ShapeButt"), "Buttocks: flat to full", true, 0.32f},
		{TEXT("bodyThighs"), TEXT("ShapeThighs"), "Slim to thick thighs", true, 0.30f},
		{TEXT("bodyCalves"), TEXT("ShapeCalves"), "Slim to thick calves", true, 0.28f},
		{TEXT("bodyArms"), TEXT("ShapeArms"), "Slim to thick arms", true, 0.28f},
	};
	constexpr int32 CreatorFaceShapeCount = UE_ARRAY_COUNT(CreatorFaceShapes);
	constexpr int32 CreatorFirstNewShape = 12;  // the first 12 are the 2025-11-25 face sliders

	int32 CreatorShapeIndex(const TCHAR* Key)
	{
		for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
		{
			if (FCString::Strcmp(CreatorFaceShapes[f].Key, Key) == 0)
			{
				return f;
			}
		}
		return INDEX_NONE;
	}

	/** The face shapes as drawn: the skull-height sliders (face length, forehead, brow ridge) scaled back together so their
	 *  sum stays within CreatorSkullBudget either way; every other slider as it is. */
	constexpr float CreatorSkullBudget = 1.2f;
	void CreatorSkullLimited(const float* In, float* Out)
	{
		static const int32 SkullShapes[] = {CreatorShapeIndex(TEXT("faceHeadHeight")), CreatorShapeIndex(TEXT("faceForehead")), CreatorShapeIndex(TEXT("faceBrowRidge"))};
		float Up = 0.0f;
		float Down = 0.0f;
		for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
		{
			Out[f] = FMath::Clamp(In[f], -1.0f, 1.0f);
		}
		for (const int32 f : SkullShapes)
		{
			if (f != INDEX_NONE)
			{
				(Out[f] > 0.0f ? Up : Down) += FMath::Abs(Out[f]);
			}
		}
		for (const int32 f : SkullShapes)
		{
			if (f != INDEX_NONE)
			{
				const float Sum = Out[f] > 0.0f ? Up : Down;
				Out[f] *= Sum > CreatorSkullBudget ? CreatorSkullBudget / Sum : 1.0f;
			}
		}
	}

	/**
	 * Ethnicity (sneed 2026-11-26: "add all the ethnicities ... this can be a picked ethnicity? and or slide"): a picked
	 * preset that sets the person's starting point, then every slider fine-tunes it. Each preset is:
	 * - a blend of MakeHuman's three ethnic base shapes (its African, Asian and European macro sliders, as the morphs
	 *   EthAfrican and EthAsian on the creator bases; European is what is left), which shape the whole face and body;
	 * - the face and build sliders' average for that people (offsets on CreatorFaceShapes), round which each person varies;
	 * - a skin tone range on the shared skin ramp with an undertone, natural hair and eye colours with how common each is,
	 *   how often the hair is an afro, and a height factor.
	 * They are broad, respectful averages: any person in game varies well beyond them and the sliders reach everything.
	 * Random people (CreatorRandomize) are drawn from all of them, weighted towards fair skin (the project's standing look
	 * rule: random baseline humans, fair skin bias).
	 */
	// Skin, fair (0) to deep (1), sRGB: the colony creator's skin slider runs along the same colours (NgSkinSwatches).
	const float CreatorSkinRamp[][3] = {{0.96f, 0.86f, 0.80f}, {0.91f, 0.80f, 0.75f}, {0.86f, 0.72f, 0.62f}, {0.78f, 0.62f, 0.50f},
		{0.64f, 0.47f, 0.36f}, {0.48f, 0.34f, 0.25f}, {0.33f, 0.23f, 0.17f}, {0.27f, 0.185f, 0.135f}};
	// Natural hair (sRGB): black, dark brown, brown, light brown, blond, auburn, red, platinum blond.
	const float CreatorHairPalette[][3] = {{0.07f, 0.06f, 0.055f}, {0.17f, 0.11f, 0.07f}, {0.32f, 0.22f, 0.14f}, {0.48f, 0.36f, 0.24f},
		{0.78f, 0.66f, 0.45f}, {0.45f, 0.20f, 0.10f}, {0.62f, 0.27f, 0.12f}, {0.88f, 0.80f, 0.62f}};
	// Irises (sRGB): dark brown, brown, hazel, green, blue, grey.
	const float CreatorEyePalette[][3] = {{0.16f, 0.09f, 0.05f}, {0.32f, 0.19f, 0.09f}, {0.46f, 0.36f, 0.16f}, {0.36f, 0.50f, 0.30f},
		{0.30f, 0.46f, 0.68f}, {0.52f, 0.56f, 0.60f}};
	enum class ECreatorUndertone : uint8 { Neutral, Pink, Olive, Golden, Warm, Red };

	struct FCreatorEthShape
	{
		const TCHAR* Key;
		float Value;
	};
	struct FCreatorEthnicity
	{
		const char* Name;
		float African;          // EthAfrican morph
		float Asian;            // EthAsian morph
		float ToneMin, ToneMax; // along CreatorSkinRamp
		ECreatorUndertone Undertone;
		float Hair[8];          // how common each CreatorHairPalette colour is
		float Eyes[6];          // how common each CreatorEyePalette colour is
		float Afro;             // chance of afro hair
		float Height;           // times the average height
		float Weight;           // added to the build's weight (-1 .. 1)
		TArray<FCreatorEthShape> Shape;  // CreatorFaceShapes key -> average
		float Common;           // how often random people are of it
	};
	const TArray<FCreatorEthnicity>& CreatorEthnicities()
	{
		static const TArray<FCreatorEthnicity> List = {
			{"Northern European", 0.0f, 0.0f, 0.03f, 0.16f, ECreatorUndertone::Pink, {4, 10, 20, 24, 26, 4, 8, 4}, {16, 4, 10, 13, 42, 15}, 0.0f, 1.03f, 0.0f,
				{{TEXT("faceHeadHeight"), 0.25f}, {TEXT("faceNoseLength"), 0.2f}, {TEXT("faceNoseDepth"), 0.2f}, {TEXT("faceEyeDepth"), 0.25f}, {TEXT("faceLips"), -0.2f}, {TEXT("faceJaw"), 0.15f}}, 13.0f},
			{"Western European", 0.0f, 0.0f, 0.03f, 0.24f, ECreatorUndertone::Neutral, {8, 22, 30, 18, 12, 4, 4, 2}, {24, 16, 16, 12, 24, 8}, 0.0f, 1.0f, 0.0f,
				{{TEXT("faceNoseBridge"), 0.15f}, {TEXT("faceNoseDepth"), 0.15f}, {TEXT("faceEyeDepth"), 0.15f}}, 15.0f},
			{"Southern European", 0.04f, 0.0f, 0.14f, 0.38f, ECreatorUndertone::Olive, {30, 38, 20, 7, 3, 2, 0, 0}, {30, 28, 20, 10, 9, 3}, 0.0f, 0.99f, 0.0f,
				{{TEXT("faceNoseBridge"), 0.3f}, {TEXT("faceNoseLength"), 0.15f}, {TEXT("faceBrowRidge"), 0.15f}, {TEXT("faceLips"), 0.1f}, {TEXT("faceBrow"), -0.1f}}, 10.0f},
			{"Eastern European", 0.0f, 0.04f, 0.02f, 0.2f, ECreatorUndertone::Neutral, {6, 16, 26, 26, 20, 2, 2, 2}, {14, 10, 12, 18, 30, 16}, 0.0f, 1.01f, 0.0f,
				{{TEXT("faceCheekbones"), 0.4f}, {TEXT("faceHeadWidth"), 0.2f}, {TEXT("faceJaw"), 0.15f}, {TEXT("faceNoseTip"), 0.15f}, {TEXT("faceEyelid"), 0.1f}}, 10.0f},
			{"Middle Eastern and North African", 0.1f, 0.02f, 0.24f, 0.52f, ECreatorUndertone::Olive, {55, 35, 8, 2, 0, 0, 0, 0}, {60, 22, 12, 5, 1, 0}, 0.0f, 0.99f, 0.0f,
				{{TEXT("faceNoseLength"), 0.35f}, {TEXT("faceNoseBridge"), 0.4f}, {TEXT("faceNoseDepth"), 0.3f}, {TEXT("faceBrowRidge"), 0.2f}, {TEXT("faceEyeDepth"), 0.2f}, {TEXT("faceLips"), 0.15f}, {TEXT("faceHeadHeight"), 0.15f}}, 7.0f},
			{"South Asian", 0.18f, 0.12f, 0.38f, 0.74f, ECreatorUndertone::Warm, {70, 27, 3, 0, 0, 0, 0, 0}, {78, 16, 5, 1, 0, 0}, 0.0f, 0.97f, 0.0f,
				{{TEXT("faceEyeSize"), 0.2f}, {TEXT("faceNoseWidth"), 0.15f}, {TEXT("faceNoseTip"), -0.15f}, {TEXT("faceLips"), 0.2f}, {TEXT("faceHeadHeight"), 0.1f}, {TEXT("faceBrowRidge"), 0.1f}}, 6.0f},
			{"Central Asian", 0.0f, 0.5f, 0.12f, 0.36f, ECreatorUndertone::Golden, {55, 30, 12, 3, 0, 0, 0, 0}, {58, 20, 14, 8, 0, 0}, 0.0f, 0.99f, 0.0f,
				{{TEXT("faceCheekbones"), 0.45f}, {TEXT("faceEyelid"), 0.4f}, {TEXT("faceHeadWidth"), 0.25f}, {TEXT("faceNoseBridge"), -0.1f}, {TEXT("faceEyeTilt"), 0.15f}}, 3.0f},
			{"East Asian", 0.0f, 1.0f, 0.04f, 0.3f, ECreatorUndertone::Golden, {85, 14, 1, 0, 0, 0, 0, 0}, {92, 8, 0, 0, 0, 0}, 0.0f, 0.98f, -0.05f,
				{{TEXT("faceEyelid"), 0.7f}, {TEXT("faceEyeTilt"), 0.25f}, {TEXT("faceNoseDepth"), -0.35f}, {TEXT("faceNoseBridge"), -0.3f}, {TEXT("faceCheekbones"), 0.3f}, {TEXT("faceHeadWidth"), 0.3f}, {TEXT("faceBrowRidge"), -0.4f}, {TEXT("faceEyeDepth"), -0.4f}, {TEXT("faceLips"), -0.1f}}, 7.0f},
			{"Southeast Asian", 0.1f, 0.8f, 0.3f, 0.56f, ECreatorUndertone::Warm, {88, 12, 0, 0, 0, 0, 0, 0}, {94, 6, 0, 0, 0, 0}, 0.0f, 0.96f, 0.0f,
				{{TEXT("faceEyelid"), 0.45f}, {TEXT("faceNoseWidth"), 0.35f}, {TEXT("faceNoseDepth"), -0.3f}, {TEXT("faceNoseTip"), 0.2f}, {TEXT("faceLips"), 0.2f}, {TEXT("faceHeadWidth"), 0.2f}, {TEXT("faceBrowRidge"), -0.25f}}, 5.0f},
			{"Pacific Islander", 0.25f, 0.4f, 0.42f, 0.66f, ECreatorUndertone::Warm, {78, 20, 2, 0, 0, 0, 0, 0}, {88, 12, 0, 0, 0, 0}, 0.1f, 1.03f, 0.25f,
				{{TEXT("faceHeadWidth"), 0.35f}, {TEXT("faceJaw"), 0.35f}, {TEXT("faceNoseWidth"), 0.4f}, {TEXT("faceLips"), 0.35f}, {TEXT("faceCheeks"), 0.3f}, {TEXT("bodyShoulders"), 0.3f}, {TEXT("bodyNeck"), 0.3f}}, 3.0f},
			{"Indigenous American", 0.05f, 0.6f, 0.32f, 0.6f, ECreatorUndertone::Red, {90, 10, 0, 0, 0, 0, 0, 0}, {94, 6, 0, 0, 0, 0}, 0.0f, 0.98f, 0.0f,
				{{TEXT("faceCheekbones"), 0.5f}, {TEXT("faceEyelid"), 0.25f}, {TEXT("faceNoseBridge"), 0.25f}, {TEXT("faceHeadWidth"), 0.25f}, {TEXT("faceJaw"), 0.2f}, {TEXT("faceEyeTilt"), 0.1f}}, 4.0f},
			{"West African", 1.0f, 0.0f, 0.76f, 1.0f, ECreatorUndertone::Warm, {94, 6, 0, 0, 0, 0, 0, 0}, {95, 5, 0, 0, 0, 0}, 0.35f, 1.0f, 0.0f,
				{{TEXT("faceNoseWidth"), 0.5f}, {TEXT("faceNostrils"), 0.4f}, {TEXT("faceNoseDepth"), -0.15f}, {TEXT("faceLips"), 0.55f}, {TEXT("faceJawJut"), 0.2f}, {TEXT("faceMouthWidth"), 0.2f}, {TEXT("faceForehead"), 0.15f}, {TEXT("bodyButt"), 0.25f}}, 5.0f},
			{"East African", 0.85f, 0.0f, 0.7f, 0.98f, ECreatorUndertone::Warm, {92, 8, 0, 0, 0, 0, 0, 0}, {93, 7, 0, 0, 0, 0}, 0.3f, 1.04f, -0.2f,
				{{TEXT("faceHeadHeight"), 0.35f}, {TEXT("faceNoseWidth"), 0.15f}, {TEXT("faceNoseLength"), 0.15f}, {TEXT("faceLips"), 0.3f}, {TEXT("faceCheekbones"), 0.25f}, {TEXT("faceHeadWidth"), -0.15f}, {TEXT("bodyShoulders"), -0.1f}}, 3.0f},
			{"Southern African", 0.9f, 0.05f, 0.58f, 0.92f, ECreatorUndertone::Warm, {93, 7, 0, 0, 0, 0, 0, 0}, {93, 7, 0, 0, 0, 0}, 0.3f, 0.98f, 0.0f,
				{{TEXT("faceCheekbones"), 0.35f}, {TEXT("faceNoseWidth"), 0.4f}, {TEXT("faceLips"), 0.35f}, {TEXT("faceEyelid"), 0.15f}, {TEXT("faceHeadWidth"), 0.1f}, {TEXT("bodyButt"), 0.2f}}, 2.0f},
			{"Melanesian and Aboriginal Australian", 0.75f, 0.05f, 0.72f, 1.0f, ECreatorUndertone::Warm, {72, 18, 4, 3, 3, 0, 0, 0}, {93, 7, 0, 0, 0, 0}, 0.4f, 1.0f, 0.0f,
				{{TEXT("faceBrowRidge"), 0.55f}, {TEXT("faceEyeDepth"), 0.4f}, {TEXT("faceNoseWidth"), 0.55f}, {TEXT("faceNostrils"), 0.3f}, {TEXT("faceLips"), 0.35f}, {TEXT("faceJawJut"), 0.2f}}, 2.0f},
		};
		return List;
	}
	// One more choice after the presets: a mix of two of them, half each.
	inline int32 CreatorEthnicityMixed() { return CreatorEthnicities().Num(); }

	/** The skin colour at Tone along CreatorSkinRamp with an undertone (sRGB). */
	void CreatorSkinFor(float Tone, ECreatorUndertone Undertone, float* Out)
	{
		constexpr int32 Last = static_cast<int32>(UE_ARRAY_COUNT(CreatorSkinRamp)) - 1;
		const float T = FMath::Clamp(Tone, 0.0f, 1.0f) * static_cast<float>(Last);
		const int32 K = FMath::Clamp(FMath::FloorToInt32(T), 0, Last - 1);
		for (int32 c = 0; c < 3; ++c)
		{
			Out[c] = FMath::Lerp(CreatorSkinRamp[K][c], CreatorSkinRamp[K + 1][c], T - static_cast<float>(K));
		}
		switch (Undertone)
		{
		case ECreatorUndertone::Pink: Out[0] *= 1.0f; Out[1] *= 0.98f; Out[2] *= 0.97f; break;
		case ECreatorUndertone::Olive: Out[0] *= 0.975f; Out[1] *= 1.0f; Out[2] *= 0.93f; break;
		case ECreatorUndertone::Golden: Out[0] *= 0.99f; Out[1] *= 1.005f; Out[2] *= 0.9f; break;
		case ECreatorUndertone::Warm: Out[0] *= 1.02f; Out[1] *= 0.99f; Out[2] *= 0.94f; break;
		case ECreatorUndertone::Red: Out[0] *= 1.04f; Out[1] *= 0.97f; Out[2] *= 0.94f; break;
		default: break;
		}
		for (int32 c = 0; c < 3; ++c)
		{
			Out[c] = FMath::Clamp(Out[c], 0.0f, 1.0f);
		}
	}

	template <typename FRandomFn>
	int32 CreatorPickWeighted(const float* Weights, int32 Count, FRandomFn&& Rand)
	{
		float Total = 0.0f;
		for (int32 i = 0; i < Count; ++i)
		{
			Total += FMath::Max(Weights[i], 0.0f);
		}
		float Pick = Rand() * Total;
		for (int32 i = 0; i < Count; ++i)
		{
			Pick -= FMath::Max(Weights[i], 0.0f);
			if (Pick <= 0.0f && Weights[i] > 0.0f)
			{
				return i;
			}
		}
		return 0;
	}
	const char* const CreatorPubicNames[] = {"None", "Natural", "Trimmed", "Strip"};

	/** One character in the creator: its gender (which base), kind, slider values, and its colonist. */
	struct FCreatorPerson
	{
		colony::Entity Thing = colony::kNoEntity;
		FSimPawnLooks Looks;      // what the colonist is drawn with (its base)
		bool bFemale = true;
		ECreatorKind Kind = ECreatorKind::Baseline;
		float Height = 1.0f;      // scale of the mesh
		float Sex = 0.0f;         // 0 .. 1 towards the other sex (Masculine on the woman's base, Feminine on the man's)
		float Older = 0.0f;
		float Weight = 0.0f;      // -1 thin .. 1 heavy
		float Muscle = 0.0f;      // -1 soft .. 1 muscular
		float Breasts = 0.0f;     // -1 small .. 1 large (woman's base)
		colony::RealFaceWeights RealFace = {};  // lifelike people: how far along each way real faces differ
		float FaceShape[CreatorFaceShapeCount] = {};  // CreatorFaceShapes, each -1 .. 1 (0 the base's own face)
		int32 Ethnicity = -1;     // CreatorEthnicities (CreatorEthnicityMixed: two of them), -1 none picked (the base's own)
		int32 EthnicityMix[2] = {-1, -1};  // a mixed person's two
		float EthAfrican = 0.0f;  // MakeHuman's African base shape, 0 .. 1 (EthAfrican morph)
		float EthAsian = 0.0f;    // and its Asian one; European is what is left
		float ImpEars = 0.0f;
		float ImpFace = 0.0f;
		float OrcFace = 0.0f;
		float OrcBody = 0.0f;
		bool bShaved = false;     // pubic stubble only
		float Horns = 0.0f;
		float Tusks = 0.0f;
		float Tail = 0.0f;
		float Genital = 0.0f;     // -1 smaller .. 1 larger (the man's genitals, the woman's labia)
		float Innie = 0.0f;       // a woman's vulva: 0 outie, 1 innie (inner lips tucked away, sneed 2026-11-30)
		float LabiaThick = 0.0f;  // a woman's outer lips: 1 thicker (any vulva, sneed 2026-12-03)
		float Pigment = 0.5f;     // 0 .. 1: how much darker the areolae and genitals are than the skin
		float ChinShadow = 0.0f;  // 0 .. 1: the scanned skin's dark crease under the lower lip, faded in (sneed 2026-11-30: off unless picked)
		// The skin rules (docs/design/skin-rules.md), each 0 .. 1: M_MH_SkinDetail's SkinFreckles and so on.
		float Freckles = 0.08f;
		float Moles = 0.3f;
		float Veins = 0.4f;       // muscle and age add to it (CreatorVeins)
		float BodyHair = -1.0f;   // forearms and shins; below 0 the usual for their sex (CreatorBodyHair)
		float Flush = 0.6f;       // how rosy fingertips, knuckles, elbows, knees, ears and nose are
		float NailDirt = 0.15f;
		float Stubble = 0.0f;     // lifelike people: a shaved beard's shadow, men only
		int32 Makeup = 0;         // lifelike people: LifelikePeople::Looks().looks, 0 none
		float MakeupAmount = 1.0f;
		colony::RaceFaceWeights RaceFace = {};  // the race's own whole faces, how much of each
		colony::UnevenWeights Uneven = {};  // how the two sides of their face differ
		colony::RaceTeeth Teeth;    // an orcoid's tusks, an impid's horns: how long the tusks are, and which have lost their tip
		float RaceFeatures = 1.0f;  // how strongly the race's own head shows
		float LipGloss = -1.0f;   // below 0 what their makeup gives, or the lips' own
		colony::BrowStyle Brows;  // lifelike people: their eyebrows (BrowHairs.h)
		bool bOwnBrowColour = false;  // else a little darker than the head hair
		float BrowColour[3] = {0.17f, 0.11f, 0.07f};
		int32 SkinScan = 0;       // whose scanned skin: Looks().skins, 0 the one everybody had before
		float SkinSeed = 0.37f;   // where this person's freckles, moles and blotches sit
		int32 Pubic = 0;          // 0 none (the default, sneed 2026-11-26), else grown pubic hair with the four controls below
		float PubicCoverage = 1.0f;
		float PubicDensity = 1.0f;
		float PubicLength = 1.0f;  // 1 natural .. 0.35 trimmed (PubicShort)
		float PubicCurl = 1.0f;    // 1 curly .. 0 straighter (PubicStraight)
		bool bJiggle = true;
		bool Jewels[CreatorJewelCount] = {};  // none by default (never generated)
		int32 Metal[CreatorJewelCount] = {};
		FCreatorMark Marks[4];     // tattoos, scars, brands, paint: only what the player picks (never generated)
		int32 HairStyle = -1;      // CreatorHairStyles; -1: the base's first (long for the woman, short for the man)
		int32 Expression = 0;      // CreatorExpressions
		float ExpressionStrength = 1.0f;
		float Units[CreatorUnitCount] = {};  // fine tuning on top of the expression
		bool bBlink = true;
		bool bTalk = false;
		int32 LiveEmotion = 0;    // facial capture test (CreatorLiveEmotions), 0 off
		bool bLiveTalk = false;
		float FaceTime = 0.0f;
		float NextBlink = 2.0f;
		float PubicLow = 0.0f;
		float Skin[3] = {0.91f, 0.80f, 0.75f};
		float Hair[3] = {0.10f, 0.08f, 0.07f};
		// Natural colour and dye over it (sneed 2026-12-08, t2; StrandHair.h FStrandHairTint): sun-lightened ends, lighter
		// streaks, and a dye colour (sRGB) when dyed. Off unless picked.
		float HairOmbre = 0.0f;
		float HairStreaks = 0.0f;
		bool bHairDyed = false;
		float HairDye[3] = {1.0f, 1.0f, 1.0f};
		bool bOwnPubicColour = false;  // else a little darker than the head hair, as is usual
		float PubicHair[3] = {0.07f, 0.055f, 0.05f};
		// Beast-Strain fur (cat ears and tail): the body hair's colour with a shade of its own, or a colour of its own.
		float FurShade = 0.25f;        // -1 darker .. 1 lighter than the hair
		float Wet = 0.0f;              // 0 dry .. 1 soaked (skin, hair and jewellery darker and glossier)
		float ElfEars = 0.0f;          // long pointed ears (Drow)
		FHarpyLook Harpy;              // wings, bird legs and swept ears on this same person (women only)
		FKinLook Kin;                  // an animal's head, paws, coat and tail on this same person
		int32 Race = 0;                // RaceArt.h: a race's own head, hands, feet, skin and what grows on it (0 with the old looks)
		float LegLength = 1.0f;        // times the body's own, thigh and shin alike
		float ArmLength = 1.0f;
		// The build past thin/heavy and soft/muscular (docs/design/body-builds.md): where fat and muscle sit, how cut the
		// muscles show, small-boned to big-boned. Weight and Muscle go on to 2 (obese, a giant of muscle).
		float FatBelly = 0.0f;
		float FatHips = 0.0f;
		float FatUpper = 0.0f;
		float MuscleTorso = 0.0f;
		float MuscleArms = 0.0f;
		float MuscleLegs = 0.0f;
		float Definition = 0.0f;
		float Frame = 0.0f;
		// What food and work have made of a colonist since (colony::Needs fat and muscle): added when drawn.
		float FatNow = 0.0f;
		float MuscleNow = 0.0f;
		float DrowTone = 0.35f;        // along CreatorDrowSkins, light .. obsidian
		bool bOwnIris = false;         // the eyes' own iris colour, else the base's
		bool bPickedIris = false;      // that colour was picked by the player: shown exactly as picked
		float Iris[3] = {0.8f, 0.05f, 0.04f};
		float IrisStrength = 1.0f;     // how strongly the colour shows (Drow: faint to vivid red)
		bool bMhEyes = false;          // "MetaHuman eyes" ticked (look value mhEyes): MetaHuman's eye shading on the eyeballs
		bool bMhFace = false;          // "MetaHuman expressions" ticked (mhFace): MetaHuman's emotion loops on the face
		bool bMhShapes = false;        // "MetaHuman face shapes" ticked (mhShapes): MetaHuman's shapes wrapped onto the head
		bool bMhRig = false;           // "Full MetaHuman face rig" ticked (mhRig): MetaHuman's controls and correctives
		bool bMhMesh = false;          // "MetaHuman mesh" ticked (mhMesh): the same person's head on MetaHuman's finer mesh
		float BreastJiggle = 0.0f;     // 0 the default (firm) .. 1 looser and bouncier
		int32 EarCover = 0;            // headgear test: 0 none, 1 covers the top of the ears, 2 covers them fully
		bool bOwnFurColour = false;
		float Fur[3] = {0.55f, 0.36f, 0.2f};

		FString Label(int32 Index) const
		{
			return FString::Printf(TEXT("%d %s %s"), Index + 1, bFemale ? TEXT("woman") : TEXT("man"), UTF8_TO_TCHAR(CreatorKindNames[static_cast<int32>(Kind)]));
		}
	};

	/** The face and build sliders' average for a person's ethnicity (0 for none; half each of a mixed person's two). */
	void CreatorShapeMean(const FCreatorPerson& P, float (&Mean)[CreatorFaceShapeCount])
	{
		for (float& M : Mean)
		{
			M = 0.0f;
		}
		const TArray<FCreatorEthnicity>& List = CreatorEthnicities();
		const bool bMixed = P.Ethnicity == CreatorEthnicityMixed();
		const int32 Parts[2] = {bMixed ? P.EthnicityMix[0] : P.Ethnicity, bMixed ? P.EthnicityMix[1] : -1};
		const float Share = bMixed ? 0.5f : 1.0f;
		for (const int32 Part : Parts)
		{
			if (!List.IsValidIndex(Part))
			{
				continue;
			}
			for (const FCreatorEthShape& Shape : List[Part].Shape)
			{
				const int32 f = CreatorShapeIndex(Shape.Key);
				if (f != INDEX_NONE)
				{
					Mean[f] += Shape.Value * Share * 1.35f;  // first pictures: the peoples' faces too alike
				}
			}
		}
	}

	/** The number a person's own real face comes from (colony::realFace): their seed's, never the seed itself. */
	uint32 CreatorFaceSeed(int32 Seed)
	{
		return HashCombine(GetTypeHash(Seed), 0xFACEu) & 0xFFFFFu;  // exact as a float
	}

	/**
	 * Lifelike people: the bones, nose, lids and jaw come from the ways real faces differ (P.RealFace), so what the old roll
	 * put on the face sliders is drawn in to a hint of itself, round the average of the people they come from now. Their body
	 * gets a natural frame (slender, broad, sturdy) beside its own roll.
	 */
	void CreatorSoftenFace(FCreatorPerson& P, const float (&RolledMean)[CreatorFaceShapeCount], uint32 Number)
	{
		const colony::RealFaceRules& Rules = LifelikePeople::Faces();
		float Mean[CreatorFaceShapeCount];
		CreatorShapeMean(P, Mean);
		const float Own = LifelikePeople::Race(P.Race).own;  // a race with faces of its own keeps a hint of the person's
		for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
		{
			if (!CreatorFaceShapes[f].bBody)
			{
				const float Peoples = FCString::Strcmp(CreatorFaceShapes[f].Key, TEXT("faceEyelid")) == 0 ? Rules.peoplesLids : Rules.peoples;
				// CreatorShapeMean makes the peoples 1.35 times as distinct as their numbers, for want of real faces.
				P.FaceShape[f] = FMath::Clamp((Mean[f] / 1.35f * Peoples + (P.FaceShape[f] - RolledMean[f]) * Rules.ownRoll + LifelikePeople::Slider(P.bFemale, CreatorFaceShapes[f].Key)) * Own
					+ LifelikePeople::RaceSlider(P.Race, P.bFemale, CreatorFaceShapes[f].Key), -1.0f, 1.0f);
			}
			else
			{
				P.FaceShape[f] = FMath::Clamp(P.FaceShape[f] - (P.FaceShape[f] - RolledMean[f]) * (1.0f - Rules.frameOwnRoll)
					+ colony::bodyFrameSlider(Rules, P.bFemale, Number, TCHAR_TO_UTF8(CreatorFaceShapes[f].Key)), -1.0f, 1.0f);
			}
		}
		P.LegLength = FMath::Clamp(P.LegLength + colony::bodyFrameSlider(Rules, P.bFemale, Number, "legLength"), 0.9f, 1.15f);
	}

	/** Somebody made by the randomizer outside a look (the gun range, the Debug creator): their own real face, the same way. */
	void CreatorOwnFace(FCreatorPerson& P, int32 Seed)
	{
		if (IsLifelikeOn() && Seed >= 0)
		{
			float RolledMean[CreatorFaceShapeCount];
			CreatorShapeMean(P, RolledMean);
			CreatorSoftenFace(P, RolledMean, CreatorFaceSeed(Seed));
			P.RealFace = colony::realFace(LifelikePeople::Faces(), CreatorFaceSeed(Seed));
			P.RaceFace = colony::raceOwnFace(LifelikePeople::Race(P.Race), P.bFemale, CreatorFaceSeed(Seed));
		}
	}

	/** A random face and build: each part spread round the ethnicity's average, most of them near it. */
	template <typename FRandomFn>
	void CreatorRandomFace(FCreatorPerson& P, FRandomFn&& Rand, bool bFace = true, bool bBody = true)
	{
		float Mean[CreatorFaceShapeCount];
		CreatorShapeMean(P, Mean);
		for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
		{
			const float Dice = (Rand() + Rand() + Rand() - 1.5f) * 2.0f;  // about -3 .. 3, spread 1
			if (CreatorFaceShapes[f].bBody ? bBody : bFace)
			{
				P.FaceShape[f] = FMath::Clamp(Mean[f] + Dice * CreatorFaceShapes[f].Spread, -1.0f, 1.0f);
			}
		}
	}

	/**
	 * A person's own shade of an eye colour (sneed 2026-12-31: eyes "have shades and variations of those colors"): lighter or darker, warmer or
	 * cooler, clearer or greyer, always still that colour. From the person's skin and hair, not from new dice: those would change everything rolled after them.
	 */
	void CreatorIrisShade(const float* Colour, const FCreatorPerson& P, float* Out)
	{
		const float Own[6] = {P.Skin[0], P.Skin[1], P.Skin[2], P.Hair[0], P.Hair[1], P.Hair[2]};
		FRandomStream Shades(static_cast<int32>(FCrc::MemCrc32(Own, sizeof(Own))));
		const float Bright = FMath::Pow(2.0f, Shades.FRandRange(-0.35f, 0.35f));
		const float Warm = Shades.FRandRange(-0.08f, 0.08f);
		const float Grey = Shades.FRandRange(0.0f, 0.22f);
		const float Light = 0.3f * Colour[0] + 0.59f * Colour[1] + 0.11f * Colour[2];
		const float Tilt[3] = {1.0f + Warm, 1.0f, 1.0f - Warm};
		for (int32 c = 0; c < 3; ++c)
		{
			Out[c] = FMath::Clamp(FMath::Lerp(Colour[c], Light, Grey) * Bright * Tilt[c], 0.02f, 0.85f);
		}
	}

	/**
	 * Gives a person an ethnicity (CreatorEthnicities, or CreatorEthnicityMixed for two of them half each): its base shape,
	 * a skin tone in its range, hair and eye colours as common there, sometimes afro hair, and a face and build round its
	 * average. bBuild also moves height and weight its way (random people; the colony creator keeps the player's).
	 */
	template <typename FRandomFn>
	void CreatorSetEthnicity(FCreatorPerson& P, int32 Index, FRandomFn&& Rand, bool bBuild)
	{
		const TArray<FCreatorEthnicity>& List = CreatorEthnicities();
		if (Index < 0 || Index > CreatorEthnicityMixed())
		{
			P.Ethnicity = -1;
			P.EthAfrican = P.EthAsian = 0.0f;
			return;
		}
		TArray<float> Common;
		for (const FCreatorEthnicity& E : List)
		{
			Common.Add(E.Common);
		}
		P.Ethnicity = Index;
		P.EthnicityMix[0] = Index < List.Num() ? Index : CreatorPickWeighted(Common.GetData(), Common.Num(), Rand);
		P.EthnicityMix[1] = P.EthnicityMix[0];
		if (Index == CreatorEthnicityMixed())
		{
			for (int32 Try = 0; Try < 8 && P.EthnicityMix[1] == P.EthnicityMix[0]; ++Try)
			{
				P.EthnicityMix[1] = CreatorPickWeighted(Common.GetData(), Common.Num(), Rand);
			}
		}
		const FCreatorEthnicity& A = List[P.EthnicityMix[0]];
		const FCreatorEthnicity& B = List[P.EthnicityMix[1]];
		P.EthAfrican = 0.5f * (A.African + B.African);
		P.EthAsian = 0.5f * (A.Asian + B.Asian);
		// Skin: in the range, the middle commoner (two dice), each parent's colouring half the time.
		const FCreatorEthnicity& Skin = Rand() < 0.5f ? A : B;
		const float ToneMin = 0.5f * (A.ToneMin + B.ToneMin);
		const float ToneMax = 0.5f * (A.ToneMax + B.ToneMax);
		float SkinColour[3];
		CreatorSkinFor(FMath::Lerp(ToneMin, ToneMax, 0.5f * (Rand() + Rand())), Skin.Undertone, SkinColour);
		P.Skin[0] = SkinColour[0], P.Skin[1] = SkinColour[1], P.Skin[2] = SkinColour[2];
		const FCreatorEthnicity& HairFrom = Rand() < 0.5f ? A : B;
		const int32 Hair = CreatorPickWeighted(HairFrom.Hair, 8, Rand);
		const float Shade = 1.0f + 0.12f * (Rand() - 0.5f);  // a little lighter or darker than the palette's
		for (int32 c = 0; c < 3; ++c)
		{
			P.Hair[c] = FMath::Clamp(CreatorHairPalette[Hair][c] * Shade, 0.0f, 1.0f);
		}
		const FCreatorEthnicity& EyesFrom = Rand() < 0.5f ? A : B;
		const int32 Eyes = CreatorPickWeighted(EyesFrom.Eyes, 6, Rand);
		P.bOwnIris = true;
		P.IrisStrength = 0.85f;
		CreatorIrisShade(CreatorEyePalette[Eyes], P, P.Iris);
		if (Rand() < 0.5f * (A.Afro + B.Afro))
		{
			P.HairStyle = 8;  // Afro (CreatorHairStyles)
		}
		if (bBuild)
		{
			P.Height *= 0.5f * (A.Height + B.Height);
			P.Weight = FMath::Clamp(P.Weight + 0.5f * (A.Weight + B.Weight), -0.8f, 0.9f);
		}
		CreatorRandomFace(P, Rand);
	}

	struct FCreatorState
	{
		TArray<FCreatorPerson> People;
		int32 Selected = 0;
		float CameraYaw = 180.0f; // the free view: looking along this yaw (180: from +X, in front of them) ...
		float CameraPitch = -8.0f; // ... and pitch, round a point by the picked one moved by FocusOffset
		FVector FocusOffset = FVector::ZeroVector;
		FVector2D LastMouse = FVector2D::ZeroVector;
		bool bHadMouse = false;
		bool bUiWantsMouse = false;
		bool bUiWantsKeys = false;
		bool bFaced = false;
		bool b4KSkin = false;      // the 4K skin, to compare with the 2K one
		bool bAutoPlayed = false;  // -CreatorPlay done
		// The animation panel: the clips made by the MakeHumanArt commandlet (-Clips), what plays, how.
		TArray<FSoftObjectPath> Clips;
		TArray<FString> ClipNames;
		TArray<FString> ClipCategories;  // the folder under Animations/<set>/ (Mixamo packs and groups), or "Mocap"
		char ClipFilter[64] = {};
		bool bClipsListed = false;
		int32 Clip = 0;
		bool bLoop = true;
		bool bEveryone = false;
		float ClipSpeed = 1.0f;
		TArray<int32> Playing;     // per person: the clip it plays, or -1
		int32 IdleClip = -1;       // standing still: a seamless breathing idle, looped (not the game's idle, which restarts)
		float DemoTime = -1.0f;   // -CreatorDemo: seconds into the self-running demo
		int32 Recorded = 0;
		int32 PanelFrames = 0;
		int32 BaseSwitches = 0;
		float CameraDistance = 420.0f;
		bool bWalk = false;
		float LegTime = 99.0f;
		int32 Leg = 0;
		colony::CellPos Middle = colony::CellPos{48, 48, 0};
		float LargestTailSwing = 0.0f;
		float LargestJiggle = 0.0f;
		float DeepestDent = 0.0f;
		// Soft-body tests (docs/design/soft-body.md): a blast 3 m in front of the picked one, a slap on its belly.
		float BlastEvery = 0.0f;   // -CreatorBlast=<seconds>: a blast that often (for clips)
		float BlastTimer = 0.0f;
		bool bBlastNow = false;
		bool bSlapNow = false;
		int32 Blasts = 0;
		float SoftDemoT = -1.0f;   // -CreatorSoftDemo: seconds into the soft-body showcase
		int32 SoftDemoStep = 0;
		TWeakObjectPtr<AActor> SoftBall;  // the soft-body demo's pressing ball
		float HairDemoT = -1.0f;   // -CreatorHairDemo: seconds into the long hair showcase
		int32 HairDemoStep = 0;
		int32 HairDemoShot = 0;
		float HairDeepest[3] = {0.0f, 0.0f, 0.0f};          // per part of the demo: hair into the body, cm
		float HairAnimatedDeepest[3] = {0.0f, 0.0f, 0.0f};  // the same hair as animated (no physics)
		float StrandDemoT = -1.0f;  // -CreatorStrandDemo: seconds into the strand hair clipping check
		int32 StrandDemoPhase = -1;
		int32 StrandDemoShot = 0;
		float StrandWalkYaw = 9999.0f;  // -CreatorStrandWalkPitch: the fixed view's yaw through the walk (over 1000: not set yet)
		int32 SoftPressFrames = 0;      // frames in which the ball's press reached the skin table
	};

	const FVector CreatorOrigin(-1695000.0, 4800.0, 0.0);

	/** The soft-body demo's ball (5 cm, a fist's size) pressing into Which (0 belly, 1 cheek, 2 thigh, -1 none) of the picked
	 *  one, Phase 0..1: in from 6 cm off the skin to 4 cm into it and back out. It is shown as a grey sphere and handed to
	 *  USoftContactSubsystem as its probe. */
	void CreatorSoftPress(FCreatorState& S, const FCreatorPerson& P, USimPawnSubsystem* Pawns, int32 Which, float Phase)
	{
		UWorld* World = Pawns ? Pawns->GetWorld() : nullptr;
		USoftContactSubsystem* Contacts = World ? World->GetSubsystem<USoftContactSubsystem>() : nullptr;
		const ASimPawnActor* Pawn = Pawns ? Pawns->FindPawn(P.Thing) : nullptr;
		const USkeletalMeshComponent* Mesh = Pawn ? Pawn->GetMakeHumanMesh() : nullptr;
		if (!Contacts || !Mesh || Which < 0)
		{
			if (Contacts)
			{
				Contacts->SetProbe(FVector::ZeroVector, FVector::ZeroVector, 0.0f);
			}
			if (AActor* Ball = S.SoftBall.Get())
			{
				Ball->SetActorHiddenInGame(true);
			}
			S.CameraYaw = 215.0f;
			return;
		}
		const float Radius = 5.0f;
		const FVector Fwd = Pawn->GetActorForwardVector();
		const FVector Right = Pawn->GetActorRightVector();
		FVector Surface;
		if (Which == 0)
		{
			// The belly bone sits 7 cm inside the skin (mh_common.add_body_soft_bones).
			Surface = Mesh->GetBoneIndex(TEXT("belly")) != INDEX_NONE ? Mesh->GetSocketLocation(TEXT("belly")) + Fwd * 7.0f : Mesh->GetSocketLocation(TEXT("spine_01")) + Fwd * 15.0f;
		}
		else if (Which == 1)
		{
			// The cheek: in front of and to the side of the head bone (which sits low in the skull, at the top of the neck).
			Surface = Mesh->GetSocketLocation(TEXT("head")) - FVector::UpVector * 3.0f + Fwd * 9.0f + Right * 4.5f;  // 7 cm up landed on the brow
		}
		else
		{
			// The front of the thigh: its soft bone lies on the thigh's axis, about 8 cm under the skin.
			Surface = (Mesh->GetBoneIndex(TEXT("thigh_soft_l")) != INDEX_NONE ? Mesh->GetSocketLocation(TEXT("thigh_soft_l")) : Mesh->GetSocketLocation(TEXT("thigh_l"))) + Fwd * 8.0f;
		}
		const float In = FMath::Sin(PI * FMath::Clamp(Phase, 0.0f, 1.0f));
		const FVector Centre = Surface + Fwd * (Radius + 6.0f - 10.0f * In);
		Contacts->SetProbe(Centre, Centre, Radius);
		if (Contacts->GetContactsLastFrame() > 0)
		{
			++S.SoftPressFrames;
		}
		static int32 LastLogged = -1;
		if (LastLogged != Which)
		{
			LastLogged = Which;
			UE_LOG(LogTemp, Display, TEXT("Soft body demo: ball pressing %s at %s"), Which == 0 ? TEXT("belly") : (Which == 1 ? TEXT("cheek") : TEXT("thigh")), *Surface.ToString());
		}
		// Seen from the side while it presses, so the skin giving round it shows (from the front the ball hid it).
		S.CameraYaw = 260.0f;
		AActor* Ball = S.SoftBall.Get();
		if (!Ball)
		{
			UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
			AStaticMeshActor* Spawned = Sphere ? World->SpawnActor<AStaticMeshActor>(Centre, FRotator::ZeroRotator) : nullptr;
			if (Spawned)
			{
				Spawned->SetMobility(EComponentMobility::Movable);
				Spawned->GetStaticMeshComponent()->SetStaticMesh(Sphere);
				Spawned->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Spawned->SetActorScale3D(FVector(Radius / 50.0));  // the engine sphere is 100 cm across
				S.SoftBall = Spawned;
				Ball = Spawned;
			}
		}
		if (Ball)
		{
			Ball->SetActorHiddenInGame(false);
			Ball->SetActorLocation(Centre);
		}
	}

	/** The build sliders beside weight and muscle: their look keys (docs/design/body-builds.md), -1 .. 1, 0 for everyone made
	 *  before they came in. */
	struct FCreatorBuildSlider
	{
		const TCHAR* Key;
		const char* Label;
		float FCreatorPerson::*Value;
		float colony::BodySliders::*Sim;
	};
	const FCreatorBuildSlider CreatorBuildSliders[] = {
		{TEXT("fatBelly"), "Fat: belly", &FCreatorPerson::FatBelly, &colony::BodySliders::fatBelly},
		{TEXT("fatHips"), "Fat: hips and legs", &FCreatorPerson::FatHips, &colony::BodySliders::fatHips},
		{TEXT("fatUpper"), "Fat: chest and arms", &FCreatorPerson::FatUpper, &colony::BodySliders::fatUpper},
		{TEXT("muscleTorso"), "Muscle: chest and back", &FCreatorPerson::MuscleTorso, &colony::BodySliders::muscleTorso},
		{TEXT("muscleArms"), "Muscle: arms", &FCreatorPerson::MuscleArms, &colony::BodySliders::muscleArms},
		{TEXT("muscleLegs"), "Muscle: legs", &FCreatorPerson::MuscleLegs, &colony::BodySliders::muscleLegs},
		{TEXT("definition"), "Muscle: smooth / cut", &FCreatorPerson::Definition, &colony::BodySliders::definition},
		{TEXT("frame"), "Petite / big-boned", &FCreatorPerson::Frame, &colony::BodySliders::frame},
	};

	colony::BodySliders CreatorBodySliders(const FCreatorPerson& P)
	{
		colony::BodySliders Out;
		Out.female = P.bFemale;
		Out.weight = P.Weight;
		Out.muscle = P.Muscle;
		for (const FCreatorBuildSlider& Slider : CreatorBuildSliders)
		{
			Out.*Slider.Sim = P.*Slider.Value;
		}
		return Out;
	}

	TAutoConsoleVariable<int32> GCreatorBodyBuilds(
		TEXT("Pawns.BodyBuilds"), 1, TEXT("1 draws the new body builds (petite to obese to giant, docs/design/body-builds.md), 0 the old bodies."), ECVF_Default);

	TAutoConsoleVariable<int32> GCreatorRaceLooks(
		TEXT("Pawns.RaceLooks"), 1, TEXT("1 draws the races (drow, orcoid, impid and the rest) with bodies of their own (docs/design/races.md), 0 as they were."), ECVF_Default);

	/** The body to draw: with what food and work have made of them, or the old one when the new builds are switched off. */
	colony::BodySliders CreatorDrawnBody(const FCreatorPerson& P)
	{
		colony::BodySliders Out = CreatorBodySliders(P);
		if (GCreatorBodyBuilds.GetValueOnGameThread() == 0)
		{
			return colony::withoutBuilds(Out);
		}
		Out.weight = FMath::Clamp(Out.weight + P.FatNow, -1.0f, 2.0f);
		Out.muscle = FMath::Clamp(Out.muscle + P.MuscleNow, -1.0f, 2.0f);
		return Out;
	}

	/** The rarer builds and where a person's fat and muscle sit, from the seed's own second stream: only looks made since
	 *  they came in ask for it (key "builds"), so everyone older stays who they were. */
	void CreatorRollBuild(FCreatorPerson& P, int32 Seed)
	{
		FRandomStream R(Seed ^ 0x2B1D5EED);
		colony::BodySliders Body = CreatorBodySliders(P);
		colony::rollBuild(Body, [&R]() { return R.FRand(); });
		P.Weight = Body.weight;
		P.Muscle = Body.muscle;
		for (const FCreatorBuildSlider& Slider : CreatorBuildSliders)
		{
			P.*Slider.Value = Body.*Slider.Sim;
		}
	}

	void CreatorSetSkin(FCreatorPerson& P, float R, float G, float B)
	{
		P.Skin[0] = R;
		P.Skin[1] = G;
		P.Skin[2] = B;
	}

	/** Drow skin: the colour at the person's DrowTone along CreatorDrowSkins. */
	void CreatorDrowSkin(FCreatorPerson& P)
	{
		const float T = FMath::Clamp(P.DrowTone, 0.0f, 1.0f) * (UE_ARRAY_COUNT(CreatorDrowSkins) - 1);
		const int32 K = FMath::Min(static_cast<int32>(T), static_cast<int32>(UE_ARRAY_COUNT(CreatorDrowSkins)) - 2);
		const FLinearColor C = FMath::Lerp(CreatorDrowSkins[K], CreatorDrowSkins[K + 1], T - K);
		CreatorSetSkin(P, C.R, C.G, C.B);
	}

	/** A race on this person (docs/design/races.md "The looks"): its build on top of their own, and its colours, a little different on
	 *  everyone (by Seed; below 0 the race's usual). With the old looks, what the races had before they got bodies of their own. */
	void CreatorWearRace(FCreatorPerson& P, int32 Race, int32 Seed)
	{
		P.Race = 0;
		if (Race <= 0 || Race >= RaceCount)
		{
			return;
		}
		FRandomStream R(static_cast<int32>(HashCombine(GetTypeHash(Seed), 0x4ACEu)));
		const auto Vary = [&R, Seed](const FLinearColor& Usual, float Light, float Warm, float (&Out)[3])
		{
			const float Shade = Seed < 0 ? 1.0f : 1.0f + R.FRandRange(-Light, Light);
			const float Tone = Seed < 0 ? 0.0f : R.FRandRange(-Warm, Warm);
			Out[0] = FMath::Clamp(Usual.R * Shade * (1.0f + Tone), 0.0f, 1.0f);
			Out[1] = FMath::Clamp(Usual.G * Shade, 0.0f, 1.0f);
			Out[2] = FMath::Clamp(Usual.B * Shade * (1.0f - Tone), 0.0f, 1.0f);
		};
		const FRaceKind& Kind = RaceKinds[Race];
		const int32 Man = P.bFemale ? 0 : 1;
		P.Kind = Race == RaceImp ? ECreatorKind::Imp : Race == RaceOrc ? ECreatorKind::Orcoid : Race == RaceDrow ? ECreatorKind::Drow
			: static_cast<ECreatorKind>(static_cast<int32>(ECreatorKind::Delver) + Race - RaceDrow - 1);
		Vary(Kind.Hair, 0.10f, 0.03f, P.Hair);
		if (GCreatorRaceLooks.GetValueOnGameThread() != 0)
		{
			P.Race = Race;
			P.Height *= Kind.Height[Man] / RaceKinds[0].Height[Man];
			P.Weight = FMath::Clamp(P.Weight + Kind.Weight[Man], -1.0f, 2.0f);
			P.Muscle = FMath::Clamp(P.Muscle + Kind.Muscle[Man], -1.0f, 2.0f);
			P.Frame = FMath::Clamp(P.Frame + Kind.Frame[Man], -1.0f, 1.0f);
			Vary(Kind.Skin, 0.13f, 0.03f, P.Skin);
			P.bOwnIris = true;
			P.IrisStrength = 1.0f;
			Vary(Kind.Iris, 0.12f, 0.03f, P.Iris);
			// Lifelike people: brows, makeup and scanned skin by the same rules as people's, as far as the race goes along (RaceFaces.json).
			const colony::RaceFace& Theirs = LifelikePeople::Race(Race);
			const uint32 RaceNumber = HashCombine(GetTypeHash(Seed), 0x4ACFu);
			P.RaceFeatures = Seed < 0 ? 1.0f : colony::raceFeatures(Theirs, RaceNumber);
			if (Seed >= 0 && IsLifelikeOn())
			{
				colony::raceSkin(Theirs, P.bFemale, RaceNumber, P.Skin);
				const float Shade = colony::raceSkinShade(Theirs, RaceNumber);
				for (float& Part : P.Skin)
				{
					Part = FMath::Clamp(Part * Shade, 0.0f, 1.0f);
				}
				colony::raceHairColour(Theirs, P.bFemale, RaceNumber, P.Hair);
				if (const std::string Style = colony::raceHair(Theirs, P.bFemale, RaceNumber); !Style.empty())
				{
					for (int32 h = 0; h < CreatorHairStyleCount; ++h)
					{
						P.HairStyle = Style == CreatorHairStyles[h].Label ? h : P.HairStyle;
					}
				}
				const colony::RaceBuild Build = colony::raceBuild(Theirs, P.bFemale, RaceNumber);
				P.Height *= Build.height;
				P.Weight = FMath::Clamp(P.Weight + Build.weight, -1.0f, 2.0f);
				P.Muscle = FMath::Clamp(P.Muscle + Build.muscle, -1.0f, 2.0f);
				P.Frame = FMath::Clamp(P.Frame + Build.frame, -1.0f, 1.0f);
				P.FatBelly = FMath::Clamp(P.FatBelly + Build.belly, -1.0f, 1.0f);
				P.FatHips = FMath::Clamp(P.FatHips + Build.hips, -1.0f, 1.0f);
				P.FatUpper = FMath::Clamp(P.FatUpper + Build.upper, -1.0f, 1.0f);
				P.Uneven = colony::unevenFace(RaceNumber, Theirs.uneven);
				P.Teeth = colony::raceTeeth(Theirs, RaceNumber);
			}
			P.Brows = colony::raceBrows(Theirs, LifelikePeople::BrowShapes(), P.bFemale, RaceNumber);
			P.Makeup = colony::raceMakeup(Theirs, LifelikePeople::Looks(), P.bFemale, RaceNumber);
			P.SkinScan = colony::ownSkin(LifelikePeople::Looks(), P.bFemale, 0.3f * P.Skin[0] + 0.59f * P.Skin[1] + 0.11f * P.Skin[2], RaceNumber);
			P.Flush = FMath::Clamp(P.Flush * Theirs.flush, 0.0f, 1.0f);
			P.Freckles = FMath::Clamp(P.Freckles * Theirs.freckles, 0.0f, 1.0f);
			if (Kind.bFur)
			{
				P.BodyHair = 0.0f;  // the coat is drawn
			}
			return;
		}
		if (Race == RaceImp)
		{
			P.Height *= P.bFemale ? 0.80f / 0.94f : 0.84f / 1.02f;
			P.Weight = FMath::Clamp(P.Weight - 0.6f, -1.0f, 2.0f);
			P.Muscle = FMath::Clamp(P.Muscle + 0.6f, -1.0f, 2.0f);
			P.ImpEars = P.ImpFace = P.Horns = P.Tail = 1.0f;
			CreatorSetSkin(P, 0.72f, 0.17f, 0.12f);
		}
		else if (Race == RaceDrow)
		{
			P.Height *= P.bFemale ? 0.97f / 0.94f : 1.0f;
			P.Weight = FMath::Clamp(P.Weight - 0.3f, -1.0f, 2.0f);
			P.Muscle = FMath::Clamp(P.Muscle + 0.3f, -1.0f, 2.0f);
			P.ElfEars = 1.0f;
			P.DrowTone = Seed < 0 ? 0.35f : R.FRandRange(0.15f, 0.75f);
			CreatorDrowSkin(P);
			P.bOwnIris = true;
			P.Iris[0] = 0.85f, P.Iris[1] = 0.05f, P.Iris[2] = 0.04f;
			P.IrisStrength = 1.0f;
		}
		else if (Race == RaceOrc)
		{
			P.Height *= P.bFemale ? 1.0f / 0.94f : 1.08f / 1.02f;
			P.Weight = FMath::Clamp(P.Weight + 0.25f, -1.0f, 2.0f);
			P.Muscle = FMath::Clamp(P.Muscle + 1.0f, -1.0f, 2.0f);
			P.OrcFace = P.Tusks = P.OrcBody = 1.0f;
			P.ImpEars = 0.45f;
			CreatorSetSkin(P, 0.42f, 0.55f, 0.32f);
		}
		// The rest had no look of their own: a person with the race's hair.
	}

	/** What leather wings take their colours from: the scales beside them, or a race's own skin (an impid's), as the look has it. */
	FKinLook CreatorWingSkin(const FCreatorPerson& P, const CreatorPeople::FLook* Look = nullptr)
	{
		FKinLook Skin = P.Kin;
		if (P.Kin.Kin <= 0 && P.Race > 0)
		{
			const auto Part = [&P, Look](const TCHAR* Key, int32 Index) { return Look ? Look->Get(Key, P.Skin[Index]) : P.Skin[Index]; };
			Skin.Base = FLinearColor(Part(TEXT("skinR"), 0), Part(TEXT("skinG"), 1), Part(TEXT("skinB"), 2)) * 0.82f;
			Skin.Mark = RaceKinds[P.Race].Dark;
			Skin.Light = RaceKinds[P.Race].Pale;
			Skin.Base.A = 1.0f;
		}
		return Skin;
	}

	/** Which race a kind in the creator is (RaceArt.h), 0 for none. */
	int32 CreatorRaceOf(ECreatorKind Kind)
	{
		switch (Kind)
		{
		case ECreatorKind::Imp: return RaceImp;
		case ECreatorKind::Orcoid: return RaceOrc;
		case ECreatorKind::Drow: return RaceDrow;
		case ECreatorKind::Delver:
		case ECreatorKind::Ashborn:
		case ECreatorKind::Warbred:
		case ECreatorKind::Frostkin: return RaceDrow + 1 + static_cast<int32>(Kind) - static_cast<int32>(ECreatorKind::Delver);
		default: return 0;
		}
	}

	/** No male harpies (sneed 2026-12-23), nor Buteos, who are the same. */
	bool CreatorWomenOnly(ECreatorKind Kind)
	{
		return Kind == ECreatorKind::Harpy || Kind == ECreatorKind::Buteos;
	}

	FLinearColor CreatorNaturalHair(const FCreatorPerson& P)
	{
		return FLinearColor(P.Hair[0], P.Hair[1], P.Hair[2]);
	}

	/** A kind's look on top of the person's gender: the inhuman parts, a build and a skin colour. Body sliders reset. */
	void CreatorSetKind(FCreatorPerson& P, ECreatorKind Kind)
	{
		Kind = CreatorWomenOnly(Kind) && !P.bFemale ? ECreatorKind::Baseline : Kind;
		P.Kind = Kind;
		const int32 Animal = Kind == ECreatorKind::Panther ? 1 : (Kind == ECreatorKind::Wolf ? 2 : (Kind == ECreatorKind::Serpentrix ? KinSerpentrix : 0));
		if (Animal != P.Kin.Kin)
		{
			P.Kin = Animal > 0 ? KinColouring(Animal, 0) : FKinLook();
			P.HairStyle = Animal > 0 ? 0 : -1;  // the coat is its hair; the styles can still be picked
		}
		if (Kind == ECreatorKind::Serpentrix)
		{
			P.Harpy = LeatherWingsFor(P.Kin, 0);
		}
		else if (Kind == ECreatorKind::Buteos)
		{
			P.Harpy = ButeosRandomLook(0, CreatorNaturalHair(P));
		}
		else if (Kind == ECreatorKind::Harpy && !P.Harpy.HasBirdLegs())
		{
			P.Harpy = HarpyRandomLook(0, CreatorNaturalHair(P));
		}
		P.Harpy.bOn = Kind == ECreatorKind::Harpy || Kind == ECreatorKind::Buteos || Kind == ECreatorKind::Serpentrix;
		P.LegLength = P.ArmLength = 1.0f;
		for (const FCreatorBuildSlider& Slider : CreatorBuildSliders)
		{
			P.*Slider.Value = 0.0f;
		}
		P.Sex = P.Older = P.Breasts = P.Genital = P.Innie = P.LabiaThick = 0.0f;
		P.Pigment = 0.5f;
		P.ImpEars = P.ImpFace = P.OrcFace = P.OrcBody = P.Horns = P.Tusks = P.Tail = P.ElfEars = 0.0f;
		P.bOwnIris = false;
		P.Weight = P.bFemale ? -0.2f : 0.0f;
		P.Muscle = 0.0f;
		P.Height = P.bFemale ? 0.94f : 1.02f;
		if (P.bFemale)
		{
			CreatorSetSkin(P, 0.91f, 0.80f, 0.75f);
			P.Hair[0] = 0.10f, P.Hair[1] = 0.08f, P.Hair[2] = 0.07f;  // black
		}
		else
		{
			CreatorSetSkin(P, 0.85f, 0.70f, 0.60f);
			P.Hair[0] = 0.32f, P.Hair[1] = 0.22f, P.Hair[2] = 0.14f;  // brown
		}
		P.Race = 0;
		const int32 Race = CreatorRaceOf(Kind);
		if (Race > 0 && (Race > RaceDrow || GCreatorRaceLooks.GetValueOnGameThread() != 0))
		{
			P.Weight = 0.0f;
			CreatorWearRace(P, Race, -1);
		}
		else if (Kind == ECreatorKind::Imp)
		{
			P.Height = P.bFemale ? 0.80f : 0.84f;
			P.Weight = -0.6f;
			P.Muscle = 0.6f;
			P.ImpEars = P.ImpFace = P.Horns = P.Tail = 1.0f;
			CreatorSetSkin(P, 0.72f, 0.17f, 0.12f);
		}
		else if (Kind == ECreatorKind::Drow)
		{
			// Long pointed ears, platinum hair, red irises, skin from the Drow range.
			P.Height = P.bFemale ? 0.97f : 1.02f;
			P.Weight = -0.3f;
			P.Muscle = 0.3f;
			P.ElfEars = 1.0f;
			P.DrowTone = 0.35f;
			CreatorDrowSkin(P);
			P.Hair[0] = 0.92f, P.Hair[1] = 0.91f, P.Hair[2] = 0.88f;
			P.bOwnIris = true;
			P.Iris[0] = 0.85f, P.Iris[1] = 0.05f, P.Iris[2] = 0.04f;
			P.IrisStrength = 1.0f;
		}
		else if (CreatorWomenOnly(Kind))
		{
			P.Muscle = 0.4f;
		}
		else if (Animal > 0)
		{
			P.Muscle = P.bFemale ? 0.25f : 0.5f;
		}
		else if (Kind == ECreatorKind::Orcoid)
		{
			P.Height = P.bFemale ? 1.0f : 1.08f;
			P.Weight = 0.25f;
			P.Muscle = 1.0f;
			P.OrcFace = P.Tusks = P.OrcBody = 1.0f;
			P.ImpEars = 0.45f;
			CreatorSetSkin(P, 0.42f, 0.55f, 0.32f);
		}
	}

	/** Scales grow no hair anywhere, whatever the person had before (docs/design/kin.md). */
	bool CreatorHairless(const FCreatorPerson& P)
	{
		return Kins[FMath::Clamp(P.Kin.Kin, 0, KinCount - 1)].bScales;
	}

	/** Hair on the forearms and shins: the slider, or the usual for their sex. */
	float CreatorBodyHair(const FCreatorPerson& P)
	{
		return CreatorHairless(P) ? 0.0f : P.BodyHair >= 0.0f ? P.BodyHair : (P.bFemale ? 0.06f : 0.55f);
	}

	/** How much the veins show: thin, muscular and older people's more. */
	float CreatorVeins(const FCreatorPerson& P)
	{
		return P.Veins <= 0.0f ? 0.0f : FMath::Clamp(P.Veins + 0.35f * FMath::Max(P.Muscle, 0.0f) + 0.25f * P.Older - 0.25f * P.Weight, 0.0f, 1.0f);
	}

	/**
	 * A random person's own skin (docs/design/skin-rules.md): freckles (often on fair skin, mostly on red hair, hardly on
	 * deep skin), moles, veins, body hair, how rosy they are. Never a scar, tattoo or jewel. By numbers of its own, so
	 * the people every seed already gives stay who they are.
	 */
	void CreatorRandomSkinRules(FCreatorPerson& P, int32 Seed)
	{
		FRandomStream SkinRandom(static_cast<int32>(HashCombine(GetTypeHash(Seed), 0x5C1Du)));
		const float Light = 0.3f * P.Skin[0] + 0.59f * P.Skin[1] + 0.11f * P.Skin[2];
		const bool bRedHair = P.Hair[0] > 0.3f && P.Hair[0] > 1.7f * P.Hair[1];
		const float FreckleChance = bRedHair ? 0.85f : FMath::GetMappedRangeValueClamped(FVector2f(0.55f, 0.85f), FVector2f(0.03f, 0.35f), Light);
		const bool bFreckled = SkinRandom.FRand() < FreckleChance;
		P.Freckles = bFreckled ? SkinRandom.FRandRange(0.35f, 0.85f) : SkinRandom.FRandRange(0.0f, 0.15f);
		P.Moles = SkinRandom.FRandRange(0.1f, 0.6f);
		P.Veins = SkinRandom.FRandRange(0.2f, 0.6f);
		P.BodyHair = P.bFemale ? SkinRandom.FRandRange(0.0f, 0.15f) : SkinRandom.FRandRange(0.25f, 0.9f);
		P.Flush = SkinRandom.FRandRange(0.4f, 0.8f);
		P.NailDirt = SkinRandom.FRandRange(0.05f, 0.4f);
		P.SkinSeed = SkinRandom.FRand();
		const uint32 LookNumber = GetTypeHash(Seed);
		P.Makeup = colony::ownMakeup(LifelikePeople::Looks(), P.bFemale, LookNumber);
		P.Brows = colony::ownBrows(LifelikePeople::BrowShapes(), P.bFemale, LookNumber);
		P.SkinScan = colony::ownSkin(LifelikePeople::Looks(), P.bFemale, Light, LookNumber);
		P.Stubble = P.bFemale ? 0.0f : SkinRandom.FRandRange(0.25f, 0.85f) * (0.55f + 0.45f * FMath::Clamp(P.BodyHair, 0.0f, 1.0f));
	}

	/**
	 * A random baseline human (sneed: every demo and test pawn comes from the creator's randomizer; baseline humans only
	 * for now): build, age and proportions spread round the average, a hair style, then an ethnicity (2026-11-26: every
	 * people, weighted towards fair skin as the standing look rule asks; one in 30 of mixed parentage) that gives the
	 * skin, hair and eye colours and a face and build of their own round its average.
	 */
	void CreatorRandomize(FCreatorPerson& P, FRandomStream& R)
	{
		CreatorSetKind(P, ECreatorKind::Baseline);
		const auto Gauss = [&R]() { return (R.FRand() + R.FRand() + R.FRand() - 1.5f) * 2.0f; };  // about -3 .. 3, spread 1
		P.Height = (P.bFemale ? 0.94f : 1.02f) * (1.0f + 0.035f * Gauss());
		P.Sex = R.FRandRange(0.0f, 0.15f);
		P.Older = R.FRand() < 0.75f ? 0.0f : R.FRandRange(0.1f, 0.6f);
		P.Weight = FMath::Clamp((P.bFemale ? -0.15f : 0.0f) + 0.32f * Gauss(), -0.8f, 0.9f);
		P.Muscle = FMath::Clamp(0.3f * Gauss(), -0.7f, 0.8f);
		P.Breasts = P.bFemale ? FMath::Clamp(0.4f * Gauss(), -0.9f, 0.9f) : 0.0f;
		P.Pigment = R.FRandRange(0.3f, 0.7f);
		P.PubicDensity = R.FRandRange(0.7f, 1.0f);
		P.PubicCurl = R.FRandRange(0.5f, 1.0f);
		// A style worn by their sex, the common ones more often (CreatorHairStyles' Common).
		P.HairStyle = CreatorRandomHair(R, P.bFemale);
		// The people they come from, then their colouring, face and build from it.
		const TArray<FCreatorEthnicity>& List = CreatorEthnicities();
		TArray<float> Common;
		for (const FCreatorEthnicity& E : List)
		{
			Common.Add(E.Common);
		}
		Common.Add(3.0f);  // mixed
		const auto Rand = [&R]() { return R.FRand(); };
		CreatorSetEthnicity(P, CreatorPickWeighted(Common.GetData(), Common.Num(), Rand), Rand, true);
		CreatorRandomSkinRules(P, R.GetCurrentSeed());
	}


	/** The skin material to show: the 2K one (the mesh's own) or the 4K one (MakeHumanArt makes both). The person's own
	 *  skin with the MetaHuman mesh ticked too: its head takes its texture places from our head (mh_headtopo.py). */
	UMaterialInterface* CreatorSkinMaterial(const FString& Base, bool b4K, const FString& Scan)
	{
		static TMap<FString, TWeakObjectPtr<UMaterialInterface>> Cache;
		const auto Load = [](const FString& Name) -> UMaterialInterface*
		{
			if (const TWeakObjectPtr<UMaterialInterface>* Found = Cache.Find(Name); Found && Found->IsValid())
			{
				return Found->Get();
			}
			UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/MakeHuman/%s.%s"), *Name, *Name));
			Cache.Add(Name, Material);
			return Material;
		};
		// Another person's scanned skin (lifelike people), where the PC has made it; everybody's one otherwise.
		if (b4K && !Scan.IsEmpty())
		{
			const FString Own = MakeHumanSkinName(Base) + LifelikeSkinSuffix(Scan);
			static TSet<FString> Missing;
			if (!Missing.Contains(Own))
			{
				if (FPackageName::DoesPackageExist(FString::Printf(TEXT("/Game/Rim3D/Generated/MakeHuman/%s"), *Own)))
				{
					if (UMaterialInterface* Scanned = Load(Own))
					{
						return Scanned;
					}
				}
				Missing.Add(Own);
			}
		}
		return Load(MakeHumanSkinName(Base) + (b4K ? TEXT("4K") : TEXT("")));
	}

	/** Whose scanned skin this person wears, by name; empty for the first one and with lifelike people off. */
	FString CreatorSkinScan(const FCreatorPerson& P)
	{
		const std::vector<colony::ScannedSkin>& Skins = LifelikePeople::Looks().skins[P.bFemale ? 0 : 1];
		return IsLifelikeOn() && P.SkinScan > 0 && P.SkinScan < static_cast<int32>(Skins.size()) ? FString(UTF8_TO_TCHAR(Skins[P.SkinScan].name.c_str())) : FString();
	}

	/** Their lips and makeup on their own skin. None on an animal's head; a race's own skin colours its lips already. */
	colony::FaceMakeup CreatorMakeup(const FCreatorPerson& P)
	{
		const FLinearColor Skin = FLinearColor::FromSRGBColor(FLinearColor(P.Skin[0], P.Skin[1], P.Skin[2]).ToFColor(false));
		colony::FaceMakeup Worn = colony::makeupOn(LifelikePeople::Looks(), P.Kin.Kin > 0 ? 0 : P.Makeup, P.MakeupAmount, P.bFemale, {Skin.R, Skin.G, Skin.B},
			GetTypeHash(P.SkinSeed), LifelikePeople::Race(P.Race).lips);
		if (P.LipGloss >= 0.0f)
		{
			Worn.gloss = FMath::Min(P.LipGloss, 1.0f);
		}
		return Worn;
	}

	/** Puts a person's sliders on its mesh: morphs, height, skin colour (and the 2K or 4K skin). */
	void CreatorApply(const FCreatorPerson& P, ASimPawnActor& Pawn, bool b4KSkin)
	{
		USkeletalMeshComponent* Mesh = Pawn.GetMakeHumanMesh();
		if (!Mesh || Pawn.GetLooks().MakeHuman != P.Looks.MakeHuman)
		{
			return;  // its new base is not on yet
		}
		Pawn.SetMetaHumanFace(P.bMhFace);
		Pawn.SetMetaHumanShapes(P.bMhShapes);
		Pawn.SetMetaHumanRig(P.bMhRig);
		// The animal's head is a shape of the base body, with the face units made for it.
		const bool bKin = P.Kin.Kin > 0;
		const bool bMhMesh = P.bMhMesh && !bKin && P.Race <= 0;  // nor has that head the races' shapes
		Pawn.SetMetaHumanHeadMesh(bMhMesh);
		Mesh = Pawn.GetMakeHumanMesh();  // the tick box may have put the other body on
		if (!Mesh)
		{
			return;
		}
		if (UMaterialInterface* Wanted = CreatorSkinMaterial(P.Looks.MakeHuman, b4KSkin, CreatorSkinScan(P)))
		{
			// The skin as its own instance (for the markings), made again when the 2K / 4K skin is swapped.
			const TMap<FString, FCreatorArea>& Areas = CreatorAreas(P.Looks.MakeHuman);
			for (int32 i = 0; i < Mesh->GetNumMaterials(); ++i)
			{
				UMaterialInterface* Now = Mesh->GetMaterial(i);
				UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Now);
				const UMaterialInterface* Base = Dynamic ? Dynamic->Parent.Get() : Now;
				if (!Base || !Base->GetName().StartsWith(MakeHumanSkinName(P.Looks.MakeHuman)))
				{
					continue;
				}
				if (!Dynamic || Base != Wanted)
				{
					Dynamic = UMaterialInstanceDynamic::Create(Wanted, Mesh);
					Mesh->SetMaterial(i, Dynamic);
				}
				// Skin realism by the person (docs/design/makehuman.md "Skin realism"): deeper skin has a stronger, tighter
				// sheen (melanin-rich skin reflects more of its light as specular and shows less scattered red), every
				// skin a little more or less oily of its own (a stable number from its colour), and older skin shows its
				// pores and fine lines more.
				{
					const float Light = 0.3f * P.Skin[0] + 0.59f * P.Skin[1] + 0.11f * P.Skin[2];
					const float Deep = FMath::Clamp((0.86f - Light) / 0.62f, 0.0f, 1.0f);
					const float Oily = FMath::Frac(1000.0f * (P.Skin[0] * 3.1f + P.Skin[1] * 7.3f + P.Skin[2] * 1.7f)) - 0.5f;
					Dynamic->SetScalarParameterValue(TEXT("Specular"), FMath::Lerp(0.35f, 0.5f, Deep));
					Dynamic->SetScalarParameterValue(TEXT("Roughness"), FMath::Clamp(FMath::Lerp(0.55f, 0.47f, Deep) - 0.06f * Oily, 0.38f, 0.62f));
					Dynamic->SetScalarParameterValue(TEXT("MicroStrength"), 0.4f + 0.3f * FMath::Clamp(P.Older, 0.0f, 1.0f));
					// Nails, creases, veins, redness, freckles, moles, body hair, age lines (the SkinRules commandlet).
					Dynamic->SetScalarParameterValue(TEXT("SkinFreckles"), P.Freckles);
					Dynamic->SetScalarParameterValue(TEXT("SkinMoles"), P.Moles);
					Dynamic->SetScalarParameterValue(TEXT("SkinBodyHair"), CreatorBodyHair(P));
					const bool bSkinClose = IsLifelikeCloseOn() && P.Kin.Kin <= 0 && P.Race <= 0 && P.Kind == ECreatorKind::Baseline;  // humans first
					Dynamic->SetScalarParameterValue(TEXT("SkinFlush"), (bSkinClose ? 0.85f : 1.5f) * P.Flush);  // the scan's own colour is flushed already
					Dynamic->SetScalarParameterValue(TEXT("SkinNailDirt"), P.NailDirt);
					Dynamic->SetScalarParameterValue(TEXT("SkinAge"), FMath::Clamp(P.Older, 0.0f, 1.0f));
					Dynamic->SetScalarParameterValue(TEXT("SkinSeed"), P.SkinSeed);
					Dynamic->SetScalarParameterValue(TEXT("SkinClose"), !bSkinClose ? 0.0f : IsSkinLivelyOn() ? 2.0f : 1.0f);
					Dynamic->SetScalarParameterValue(TEXT("SkinOil"), 0.4f + 0.8f * Oily);
					// No bare scalp under a hairstyle; none painted on a head that shows its skin on purpose.
					const int32 HairWorn = CreatorHairless(P) || P.Kin.Kin > 0 ? 0 : (P.HairStyle >= 0 ? P.HairStyle : (P.bFemale ? 1 : 5));
					Dynamic->SetScalarParameterValue(LifelikeStubbleParam, P.bFemale || P.Kin.Kin > 0 || CreatorHairless(P) ? 0.0f : P.Stubble);
					const colony::FaceMakeup Worn = CreatorMakeup(P);
					Dynamic->SetVectorParameterValue(LifelikeShadowParam, FLinearColor(Worn.shadow[0], Worn.shadow[1], Worn.shadow[2], Worn.shadow[3]));
					Dynamic->SetVectorParameterValue(LifelikeLipParam, FLinearColor(Worn.lip[0], Worn.lip[1], Worn.lip[2], Worn.lip[3]));
					Dynamic->SetScalarParameterValue(LifelikeLinerParam, Worn.liner);
					Dynamic->SetScalarParameterValue(LifelikeBlushParam, Worn.blush);
					Dynamic->SetScalarParameterValue(LifelikeGlossParam, Worn.gloss);
					Dynamic->SetScalarParameterValue(LifelikeScalpParam, LifelikePeople::Scalp(CreatorHairStyles[FMath::Clamp(HairWorn, 0, CreatorHairStyleCount - 1)].Label));
					Dynamic->SetVectorParameterValue(TEXT("SkinHairColour"), FLinearColor::FromSRGBColor(FLinearColor(P.Hair[0] * 0.8f, P.Hair[1] * 0.8f, P.Hair[2] * 0.8f).ToFColor(false)));
					// The muscles' own lines (muscle_normal.png, tools/makehuman/mh_muscle_map.py) and veins, by the build; the veins slider at nothing still means none.
					const colony::BodySliders Body = CreatorDrawnBody(P);
					Dynamic->SetScalarParameterValue(TEXT("MuscleDefinition"), colony::muscleDefinition(Body));
					Dynamic->SetScalarParameterValue(TEXT("SkinVeins"), P.Veins <= 0.0f ? 0.0f : FMath::Max(CreatorVeins(P), colony::veins(Body)));
				}
				for (int32 m = 0; m < 4; ++m)
				{
					const FCreatorMark& Mark = P.Marks[m];
					const FCreatorArea* Area = Areas.Find(Mark.Area);
					if (!Mark.bOn || !Area)
					{
						Dynamic->SetVectorParameterValue(*FString::Printf(TEXT("Mark%dB"), m), FLinearColor(0, 0, 0, 0));
						continue;
					}
					// Texture across and up the stamp (the skin's texture stretches differently each way).
					const float Across = Area->ScaleAcross * Mark.Size / 100.0f;
					const float Up = Area->Scale * Mark.Size / 100.0f;
					Dynamic->SetVectorParameterValue(*FString::Printf(TEXT("Mark%dA"), m),
						FLinearColor(Area->U, Area->V, Area->Angle + FMath::DegreesToRadians(Mark.Angle), Across));
					Dynamic->SetVectorParameterValue(*FString::Printf(TEXT("Mark%dB"), m),
						FLinearColor(static_cast<float>(Mark.Design), Mark.Opacity, static_cast<float>(CreatorMarkKind(Mark.Design)), Up));
					Dynamic->SetVectorParameterValue(*FString::Printf(TEXT("Mark%dC"), m),
						FLinearColor::FromSRGBColor(FLinearColor(Mark.Colour[0], Mark.Colour[1], Mark.Colour[2]).ToFColor(false)));
				}
			}
		}
		const auto Set = [Mesh](const TCHAR* Name, float Value) { Mesh->SetMorphTarget(Name, FMath::Clamp(Value, 0.0f, 1.0f), false); };
		Set(P.bFemale ? TEXT("Masculine") : TEXT("Feminine"), P.Sex);
		Set(TEXT("Older"), P.Older);
		// Never another person's head shape (Ada's on women, Taro's on men; mh_headmesh.py): it stood in front of this
		// person's eyes and hair, and MetaHuman mesh is meant to keep the person (sneed 2026-12-25). The shape is only used
		// while building the MetaHuman-layout mesh, to find which point belongs where.
		Set(TEXT("MetaHumanHead"), 0.0f);
		// With MetaHuman mesh, a MetaHuman body type's form below the head (mh_bodyform.py: f_med_nrw on women, m_med_nrw
		// on men), on our own skeleton and anatomy.
		Set(TEXT("MetaHumanBody"), bMhMesh ? 1.0f : 0.0f);
		// Thin to obese, soft to a giant, where it sits, petite to big-boned (ColonySim/BodyBuild.h). "Less of it here" is a
		// negative weight, so these are not clamped.
		const colony::BodySliders Build = CreatorDrawnBody(P);
		for (const colony::BodyMorph& Morph : colony::bodyMorphs(Build))
		{
			Mesh->SetMorphTarget(FName(UTF8_TO_TCHAR(Morph.name)), Morph.weight, false);
		}
		Pawn.SetBodyBuild(colony::bodyGirth(Build), colony::clothBend(Build));
		Set(TEXT("BreastsLarge"), P.bFemale ? P.Breasts : 0.0f);
		Set(TEXT("BreastsSmall"), P.bFemale ? -P.Breasts : 0.0f);
		// Headgear that covers the ears tucks pointed ears in: fully covered, back to a human ear's size (nothing pokes out
		// of a helmet); only the top covered, their tips pulled down under it.
		const float EarKeep = P.EarCover == 2 ? 0.0f : (P.EarCover == 1 ? 0.35f : 1.0f);
		Set(TEXT("ImpEars"), P.ImpEars * EarKeep);
		Set(TEXT("ElfEars"), P.ElfEars * EarKeep);
		const bool bHarpy = P.Harpy.bOn && (P.bFemale || !P.Harpy.bBirdLegs);  // a bird's legs are made on the woman; wings sit on anyone
		Set(TEXT("HarpyEars"), bHarpy ? P.Harpy.Ears * EarKeep : 0.0f);
		Set(TEXT("ImpFace"), P.ImpFace);
		Set(TEXT("OrcFace"), P.OrcFace);
		Set(TEXT("OrcBody"), P.OrcBody);
		// No mix of sliders deforms the skull (sneed 2026-11-26: "the skull is .. a conehead?"): the two ethnic base shapes
		// share one whole between them, and the sliders that raise or lower the top of the head (face length, forehead,
		// brow ridge: each about 2 cm at full) add up to at most CreatorSkullBudget of one slider's worth either way.
		const float EthSum = P.EthAfrican + P.EthAsian;
		// A person's face sliders and peoples' faces are made for a person's head: on an animal's they drag its brow and jaw out of
		// place. It has sliders of its own (KinSliders).
		const bool bOwnFace = P.Kin.Kin <= 0;
		const float EthKeep = IsLifelikeOn() ? LifelikePeople::Race(P.Race).own : 1.0f;
		const float EthScale = !bOwnFace ? 0.0f : EthSum > 1.0f ? 1.0f / EthSum : 1.0f;
		Set(TEXT("EthAfrican"), P.EthAfrican * EthScale * EthKeep);
		Set(TEXT("EthAsian"), P.EthAsian * EthScale * EthKeep);
		float Skull[CreatorFaceShapeCount];
		CreatorSkullLimited(P.FaceShape, Skull);
		for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
		{
			Skull[f] = bOwnFace || CreatorFaceShapes[f].bBody ? Skull[f] : 0.0f;
			Set(*(FString(CreatorFaceShapes[f].Morph) + TEXT("Lo")), -Skull[f]);
			Set(*(FString(CreatorFaceShapes[f].Morph) + TEXT("Hi")), Skull[f]);
		}
		// Lifelike people: the ways real faces differ, either way along each. An animal's head keeps its own; a race's
		// bears them on top of its features, as much as they allow.
		const bool bRealFace = IsLifelikeOn() && bOwnFace;
		const colony::RealFaceWeights RealWays = bRealFace ? colony::raceRealFace(LifelikePeople::Race(P.Race), P.RealFace) : colony::RealFaceWeights{};
		for (int32 Way = 0; Way < colony::kRealFaceWays; ++Way)
		{
			Mesh->SetMorphTarget(LifelikePeople::RealMorph(Way), RealWays[Way], false);
		}
		// The iris in the middle of its lids (mh_eyes.py: MakeHuman's own man looks towards his nose). Humans first; the races follow.
		Mesh->SetMorphTarget(TEXT("EyesSet"), bRealFace && IsLifelikeCloseOn() && P.Race <= 0 && P.Kind == ECreatorKind::Baseline ? 1.0f : 0.0f, false);
		for (int32 Way = 0; Way < colony::kUnevenWays; ++Way)
		{
			Mesh->SetMorphTarget(LifelikePeople::UnevenMorph(Way), bRealFace ? P.Uneven[Way] : 0.0f);
		}
		// The race's teeth take these from the body as every worn piece does its sliders (SyncGarmentMorphs); the body has no such shapes.
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const TCHAR* Named = Side == 0 ? TEXT("Left") : TEXT("Right");
			const bool bTeeth = bRealFace && P.Race == RaceOrc;
			const bool bHorns = bRealFace && P.Race == RaceImp;
			Mesh->SetMorphTarget(*FString::Printf(TEXT("RaceOrcTusk%s"), Named), bTeeth ? P.Teeth.longer[Side] : 0.0f);
			for (int32 Face = 0; Face < colony::kRaceFaces; ++Face)
			{
				Mesh->SetMorphTarget(*FString::Printf(TEXT("RaceOrcChip%d%s"), Face, Named), bTeeth && P.Teeth.chipped[Side] ? P.RaceFace[Face] : 0.0f);
				Mesh->SetMorphTarget(*FString::Printf(TEXT("RaceImpChip%d%s"), Face, Named), bHorns && P.Teeth.chipped[Side] ? P.RaceFace[Face] : 0.0f);
			}
		}
		Set(TEXT("NoHorns"), 1.0f - P.Horns);
		Set(TEXT("NoTusks"), 1.0f - P.Tusks);
		Set(TEXT("NoTail"), 1.0f - P.Tail);
		Set(TEXT("CatHead"), P.Kind == ECreatorKind::Beast ? 1.0f : 0.0f);  // no human ears
		Set(TEXT("PubicShort"), P.bShaved ? 0.0f : (1.0f - P.PubicLength) / 0.65f);
		Set(TEXT("PubicStraight"), P.bShaved ? 0.0f : 1.0f - P.PubicCurl);
		Set(TEXT("PubicStubble"), P.bShaved ? 1.0f : 0.0f);
		Mesh->SetCustomPrimitiveDataFloat(4, P.Pubic == 0 || CreatorHairless(P) ? 0.0f : P.PubicDensity);
		Mesh->SetCustomPrimitiveDataFloat(5, P.PubicCoverage);
		Mesh->SetCustomPrimitiveDataFloat(12, P.Wet);  // MakeHumanArt's MhAddWetness on every material
		if (UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()))
		{
			Anim->SetSoftTissueEnabled(P.bJiggle);
			Anim->SetBreastJiggle(P.BreastJiggle);
			Anim->SetBreastSize(P.bFemale ? P.Breasts : -1.0f, Build.weight);
			Anim->SetButtSize(P.FaceShape[CreatorShapeIndex(TEXT("bodyButt"))]);
			Anim->SetBodySoftness(Build.weight, Build.muscle, P.Older);
			// The tail bones swing only under a tail on show (the imp's, or the Beast-Strain's furred one on the same bones).
			Anim->SetTailAmount(P.Kind == ECreatorKind::Beast || bKin || RaceKinds[P.Race].bTail ? 1.0f : P.Tail);
			// A race's longer arms and fingers and bigger hands and feet are the skeleton's: a fist closes where its own fingers bend.
			const FRaceReach& Reach = RaceKinds[bKin ? 0 : P.Race].Reach[P.bFemale ? 0 : 1];
			colony::BodyPose Pose = colony::bodyPose(Build);
			Pose.arm += Reach.Arm;
			Pose.hand *= Reach.Hand;
			Pose.foot *= Reach.Foot;
			Pose.finger = Reach.Finger;
			Anim->SetBodyPose(Pose);
			Anim->SetLimbLengths(P.LegLength, bHarpy && P.Harpy.bBirdLegs ? P.Harpy.Shin : 1.0f, P.ArmLength * Reach.ArmLength);
		}
		Set(TEXT("GenitalLarge"), P.Genital);
		Set(TEXT("GenitalSmall"), -P.Genital);
		Set(TEXT("GenitalInnie"), P.bFemale ? P.Innie : 0.0f);
		// The size morph pushes the whole vulva out along its normals, the inner lips too: worn with the innie, the
		// corrective tucks them back in at the larger sizes (sneed 2026-12-03, tools/makehuman/mh_creator.py "corrective").
		Set(TEXT("GenitalInnieLarge"), P.bFemale ? P.Innie * FMath::Max(P.Genital, 0.0f) : 0.0f);
		Set(TEXT("LabiaThick"), P.bFemale ? P.LabiaThick : 0.0f);
		Mesh->SetCustomPrimitiveDataFloat(3, P.Pigment);
		Mesh->SetCustomPrimitiveDataFloat(6, P.ChinShadow);  // M_MH_SkinDetail's SkinMouthChin
		// The face: the expression, the fine tuning, a blink now and then, talking.
		float Face[CreatorUnitCount];
		for (int32 u = 0; u < CreatorUnitCount; ++u)
		{
			Face[u] = P.Units[u];
		}
		// A body with ARKit's face shapes wears the expression, blink and talking as ARKit curves on them
		// (PawnExpressions.h); the fine tuning stays on MakeHuman's units.
		const FCreatorExpression& Expression = CreatorExpressions[FMath::Clamp(P.Expression, 0, static_cast<int32>(UE_ARRAY_COUNT(CreatorExpressions)) - 1)];
		const FPawnFaceMocapLibrary& Arkit = FPawnFaceMocapLibrary::Get();
		const bool bArkit = Pawn.HasArkitFace() && Arkit.CanDrive();
		float Curves[FPawnFaceMocapLibrary::Channels] = {};
		if (bArkit)
		{
			Arkit.AddNamedCurves(PawnArkitExpression(Expression.Name), P.ExpressionStrength, Curves);
		}
		else
		{
			for (const TPair<int32, float>& Unit : Expression.Units)
			{
				Face[Unit.Key] += Unit.Value * P.ExpressionStrength;
			}
		}
		const auto Curve = [&Arkit, &Curves](const TCHAR* Name) -> float&
		{
			static float Spare = 0.0f;
			const int32 Channel = Arkit.ChannelIndex(Name);
			return Channel == INDEX_NONE ? Spare : Curves[Channel];
		};
		if (P.bBlink && P.NextBlink - P.FaceTime < 0.14f && P.NextBlink > P.FaceTime)
		{
			if (bArkit)
			{
				Curve(TEXT("eyeBlinkLeft")) = Curve(TEXT("eyeBlinkRight")) = 1.0f;
			}
			else
			{
				Face[CreatorUnitEyeLeftClosure] = Face[CreatorUnitEyeRightClosure] = 1.0f;
			}
		}
		if (P.bTalk)
		{
			const float T = P.FaceTime;
			const float Open = FMath::Max(0.0f, 0.22f * FMath::Sin(T * 13.0f) + 0.12f * FMath::Sin(T * 7.3f + 1.0f) + 0.05f);
			const float Round = FMath::Max(0.0f, 0.25f * FMath::Sin(T * 5.1f + 2.0f));
			if (bArkit)
			{
				Curve(TEXT("jawOpen")) += Open;
				Curve(TEXT("mouthFunnel")) += Round * 0.6f;
				Curve(TEXT("mouthPucker")) += Round * 0.5f;
			}
			else
			{
				Face[CreatorUnitMouthOpen] += Open;
				Face[CreatorUnitMouthPursing] += Round;
			}
		}
		// A live face (facial capture, ASimPawnActor::UpdateLiveFace) moves the face units itself.
		const bool bLiveFace = Pawn.IsLiveFaceActive();
		const FPawnEyes Eyes = FPawnEyes::Take(Arkit, Curves);
		for (int32 u = 0; u < CreatorUnitCount && !bLiveFace; ++u)
		{
			Set(*(FString(TEXT("Face_")) + CreatorUnits[u]), Face[u]);
		}
		for (int32 c = 0; c < FPawnFaceMocapLibrary::Channels && bArkit && !bLiveFace; ++c)
		{
			const float Amount = FMath::Clamp(FMath::Min(Curves[c], 1.0f) * Arkit.Gain[c], 0.0f, Arkit.MaxDirect);
			const float Reach = KinLidReach(P.Kin, Pawn.GetKinHeadWeight(), Arkit.Direct[c]);
			Mesh->SetMorphTarget(Arkit.Direct[c], Amount * Reach, false);
			if (const FName Unit = KinFaceUnit(P.Kin.Kin, Arkit.Direct[c]); !Unit.IsNone())
			{
				Mesh->SetMorphTarget(Unit, Amount * Reach * Pawn.GetKinHeadWeight(), false);
			}
		}
		if (bKin && !bLiveFace)
		{
			const float Ears = bArkit && Pawn.GetKinHeadWeight() > 0.0f && !Pawn.WearsDrawnHeadwear() ? KinEarsForFace(Curves) : 0.0f;
			Mesh->SetMorphTarget(KinEarBackL, Ears, false);
			Mesh->SetMorphTarget(KinEarBackR, Ears, false);
			const float Frill = bArkit && Pawn.GetKinHeadWeight() > 0.0f && !Pawn.WearsDrawnHeadwear() ? KinFrillForFace(Curves) : 0.0f;
			Mesh->SetMorphTarget(KinFrillHalf, KinFrillHalfFor(Frill), false);
			Mesh->SetMorphTarget(KinFrillOpen, KinFrillOpenFor(Frill), false);
		}
		// Wrinkles by how far each group's units are on: forehead (brows up), brow furrow (brows down), smile (mouth
		// corners, squint), nose (scrunch). The skin material reads them as custom primitive data 8 to 11.
		const auto U = [&Face](const TCHAR* Name)
		{
			for (int32 u = 0; u < CreatorUnitCount; ++u)
			{
				if (FCString::Strcmp(CreatorUnits[u], Name) == 0)
				{
					return FMath::Clamp(Face[u], 0.0f, 1.0f);
				}
			}
			return 0.0f;
		};
		// The forehead creases run across the whole brow: full for a brow raise, less for the outer ends, little for the
		// inner ends (sad, afraid: across the whole forehead it looked wrong), and all a little softer.
		const float Forehead = 0.8f * FMath::Max3(FMath::Max(U(TEXT("EyebrowsLeftUp")), U(TEXT("EyebrowsRightUp"))),
			0.35f * FMath::Max(U(TEXT("EyebrowsLeftInnerUp")), U(TEXT("EyebrowsRightInnerUp"))), 0.7f * FMath::Max(U(TEXT("EyebrowsLeftExternUp")), U(TEXT("EyebrowsRightExternUp"))));
		const float Furrow = FMath::Max3(U(TEXT("EyebrowsLeftDown")), U(TEXT("EyebrowsRightDown")), U(TEXT("NoseCompression")));
		const float Smile = FMath::Max3(U(TEXT("MouthCornerPuller")), 0.7f * FMath::Max(U(TEXT("EyeLeftSlit")), U(TEXT("EyeRightSlit"))), U(TEXT("MouthUpwardRetraction")));
		const float Nose = FMath::Max3(U(TEXT("NoseLeftElevation")), U(TEXT("NoseRightElevation")), U(TEXT("NoseDepression")));
		if (!bLiveFace)
		{
			const FVector4f FromCurves = bArkit ? Arkit.Wrinkles(Curves) : FVector4f(0.0f, 0.0f, 0.0f, 0.0f);
			Mesh->SetCustomPrimitiveDataVector4(8, FVector4(FMath::Max(Forehead, FromCurves.X), FMath::Max(Furrow, FromCurves.Y), FMath::Max(Smile, FromCurves.Z), FMath::Max(Nose, FromCurves.W)));
		}
		Mesh->SetRelativeScale3D(FVector(P.Height));
		// Hair colours: head hair and brows the picked colour (brows a touch darker), pubic hair a little darker than the head
		// hair unless it has its own. The hair materials' Tint multiplies their texture.
		const auto Linear = [](const float* C) { return FLinearColor::FromSRGBColor(FLinearColor(C[0], C[1], C[2]).ToFColor(false)); };
		const float PubicDefault[3] = {P.Hair[0] * 0.72f, P.Hair[1] * 0.70f, P.Hair[2] * 0.70f};
		const FLinearColor HairColour = Linear(P.Hair);
		// The wig further off shows a dyed head in its dye (the strands up close blend it in the hair material).
		const FLinearColor WigColour = P.bHairDyed ? Linear(P.HairDye) * 0.6f + HairColour * 0.4f : HairColour;
		const FLinearColor PubicColour = Linear(P.bOwnPubicColour ? P.PubicHair : PubicDefault);
		// Eyelashes (sneed 2026-11-28: "regular lashes should just be black ... platinum is a drow feature"): near black with
		// a hint of the hair's colour (an auburn or blond person's lashes are a very dark brown), the hair's own colour only
		// on the Drow. Their material was never tinted, so everyone had the texture's own pale, almost white lashes.
		const float LashColour[3] = {
			P.Kind == ECreatorKind::Drow ? P.Hair[0] : FMath::Lerp(0.035f, P.Hair[0], 0.18f),
			P.Kind == ECreatorKind::Drow ? P.Hair[1] : FMath::Lerp(0.030f, P.Hair[1], 0.18f),
			P.Kind == ECreatorKind::Drow ? P.Hair[2] : FMath::Lerp(0.027f, P.Hair[2], 0.18f)};
		const FLinearColor LashTint = Linear(LashColour);
		const float RaceIris = IsLifelikeOn() ? LifelikePeople::Race(P.Race).irisSize : 1.0f;
		const float BrowShade = IsLifelikeOn() ? LifelikePeople::Race(P.Race).browShade : 1.0f;  // Drow: dark brows under platinum hair
		// "Lifelike people" ticked: the eye with real depth and lashes of single hairs (EyeLife commandlet, docs/design/eyes.md). Humans first; the
		// races follow once sneed likes them. The wet pieces round the eyes are everybody's, under the same box.
		const bool bLifeEye = IsLifelikeCloseOn() && !bKin && P.Race <= 0 && P.Kind == ECreatorKind::Baseline;
		static TWeakObjectPtr<UMaterialInterface> CreatorLifeLash;
		if (bLifeEye && !CreatorLifeLash.IsValid())
		{
			CreatorLifeLash = LoadObject<UMaterialInterface>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, MakeHumanLashLifeMaterial), nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		const TArray<FName> Slots = Mesh->GetMaterialSlotNames();
		const bool bLifeLash = bLifeEye && CreatorLifeLash.IsValid() && Slots.ContainsByPredicate([](const FName& Name) { return Name.ToString().Contains(MakeHumanLashLifeSlot); });
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			const FString Slot = Slots[i].ToString();
			if (Slot.Contains(TEXT("eyelash")))
			{
				const bool bLifeSlot = Slot.Contains(MakeHumanLashLifeSlot);
				Mesh->ShowMaterialSection(i, 0, bLifeSlot ? bLifeLash : Slot.Contains(TEXT("eyelash_pieces")) ? IsLifelikeCloseOn() : !bLifeLash, 0);
				if (bLifeSlot && bLifeLash)
				{
					UMaterialInstanceDynamic* Lash = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(i));
					if (!Lash || Lash->Parent != CreatorLifeLash.Get())
					{
						Lash = Mesh->CreateDynamicMaterialInstance(i, CreatorLifeLash.Get());
					}
					if (Lash)
					{
						Lash->SetScalarParameterValue(TEXT("LashLong"), P.Looks.MakeHuman.Contains(TEXT("Male"), ESearchCase::CaseSensitive) ? 0.72f : IsSkinLivelyOn() ? 0.78f : 1.0f);
					}
				}
			}
			const bool bPubic = Slot.Contains(TEXT("Pubic"));
			const bool bBrow = Slot.Contains(TEXT("eyebrow"));
			const bool bLash = Slot.Contains(TEXT("eyelash"));
			const bool bHead = !bPubic && !bLash && !Slot.Contains(TEXT("lash")) && CreatorIsHairSlot(Slot);
			if (!bPubic && !bBrow && !bHead && !bLash)
			{
				continue;
			}
			UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(i));
			if (!Dynamic)
			{
				Dynamic = Mesh->CreateDynamicMaterialInstance(i);
			}
			if (Dynamic)
			{
				Dynamic->SetVectorParameterValue(TEXT("Tint"), bPubic ? PubicColour : (bLash ? LashTint : (bBrow ? (P.bOwnBrowColour ? Linear(P.BrowColour) : HairColour * (0.8f * BrowShade)) : WigColour)));
				if (bBrow && Dynamic->Parent)
				{
					// Real brow hairs, or the body's own drawing when the box is off.
					static const FName BrowPicture(TEXT("BaseColor"));
					UTexture* Brow = IsLifelikeOn() ? LifelikePeople::Brows(!P.Looks.MakeHuman.Contains(TEXT("Male"), ESearchCase::CaseSensitive), P.Brows, GetTypeHash(P.SkinSeed)) : nullptr;
					if (!Brow)
					{
						Dynamic->Parent->GetTextureParameterValue(BrowPicture, Brow);
					}
					if (Brow)
					{
						Dynamic->SetTextureParameterValue(BrowPicture, Brow);
					}
				}
			}
		}
		// Only the chosen jewellery shows, in its metal.
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			const FString Slot = Slots[i].ToString();
			if (!Slot.Contains(TEXT("Jewel_")))
			{
				continue;
			}
			bool bShow = false;
			int32 MetalIndex = 0;
			for (int32 j = 0; j < CreatorJewelCount; ++j)
			{
				for (const TCHAR* Key : CreatorJewels[j].Keys)
				{
					if (Key && Slot.EndsWith(Key))
					{
						bShow = P.Jewels[j] && !(j < CreatorEarJewels && P.Kind == ECreatorKind::Beast);  // ear piercings: no human ears
						MetalIndex = P.Metal[j];
					}
				}
			}
			Mesh->ShowMaterialSection(i, 0, bShow, 0);
			if (bShow)
			{
				UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(i));
				if (!Dynamic)
				{
					Dynamic = Mesh->CreateDynamicMaterialInstance(i);
				}
				if (Dynamic)
				{
					Dynamic->SetVectorParameterValue(TEXT("Tint"), CreatorMetalColours[FMath::Clamp(MetalIndex, 0, 5)]);
					Dynamic->SetScalarParameterValue(TEXT("Roughness"), MetalIndex == 3 ? 0.55f : (MetalIndex == 5 ? 0.35f : 0.22f));
				}
			}
		}
		// Eyes: the iris in the person's own colour (Drow red), or the base's; a kin's are its coat's.
		const float KinEyes[3] = {P.Kin.Eyes.R, P.Kin.Eyes.G, P.Kin.Eyes.B};
		const float* EyeColour = bKin ? KinEyes : P.Iris;
		const bool bOwnEyes = bKin || P.bOwnIris;
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			const FString Slot = Slots[i].ToString();
			if (!Slot.Contains(TEXT("high_poly")) && !Slot.Contains(TEXT("low_poly")))
			{
				continue;
			}
			// "MetaHuman eyes" ticked: MetaHuman's own eye material on the same eyeballs (MetaHumanEyes commandlet), else the
			// body's own eye material.
			static TWeakObjectPtr<UMaterialInterface> CreatorMhEye;
			if (P.bMhEyes && !CreatorMhEye.IsValid())
			{
				CreatorMhEye = LoadObject<UMaterialInterface>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, MakeHumanMhEyeInstance), nullptr, LOAD_NoWarn | LOAD_Quiet);
			}
			const TArray<FSkeletalMaterial>& AssetSlots = Mesh->GetSkeletalMeshAsset()->GetMaterials();
			UMaterialInterface* EyeOwn = AssetSlots.IsValidIndex(i) ? AssetSlots[i].MaterialInterface.Get() : nullptr;
			// A kin's eye is always our own material: MetaHuman's has no slit pupil and a person's small iris.
			UMaterialInterface* EyeWanted = P.bMhEyes && !bKin && CreatorMhEye.IsValid() ? CreatorMhEye.Get() : EyeOwn;
			static TWeakObjectPtr<UMaterialInterface> CreatorLifeEye;
			if (bLifeEye && !CreatorLifeEye.IsValid())
			{
				CreatorLifeEye = LoadObject<UMaterialInterface>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, MakeHumanEyeLifeMaterial), nullptr, LOAD_NoWarn | LOAD_Quiet);
			}
			if (bLifeEye && EyeWanted == EyeOwn && CreatorLifeEye.IsValid())
			{
				EyeWanted = CreatorLifeEye.Get();
			}
			UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(i));
			if (!Dynamic || (EyeWanted && Dynamic->Parent != EyeWanted))
			{
				Dynamic = EyeWanted ? Mesh->CreateDynamicMaterialInstance(i, EyeWanted) : Mesh->CreateDynamicMaterialInstance(i);
			}
			if (Dynamic && EyeWanted && EyeWanted == CreatorMhEye.Get())
			{
				// MetaHuman's custom iris in the picked colour itself (MetaHumanEyes commandlet: its palette lookups became
				// "Iris Colour Primary" and "Iris Colour Secondary", linear; sneed 2026-12-10, the picked hue had landed on
				// MetaHuman's dark browns whatever the colour). The secondary is the same colour deeper, as real irises
				// darken towards the rim; strength (the Drow's faint to vivid red) is the saturation. Without a pick, the
				// material's own hazel brown.
				const FLinearColor Picked = Linear(EyeColour);
				const FLinearColor Primary = bOwnEyes ? Picked : FLinearColor(0.16f, 0.085f, 0.03f);
				Dynamic->SetVectorParameterValue(TEXT("Iris Colour Primary"), Primary);
				// The ring round it: each random person's deeper or paler, warmer or cooler.
				const bool bOwnRing = P.bOwnIris && !P.bPickedIris && !bKin;
				const float RingWarm = bOwnRing ? 0.24f * (FMath::Frac(P.SkinSeed * 9.17f) - 0.5f) : 0.0f;
				const float RingDeep = bOwnRing ? FMath::Lerp(0.30f, 0.65f, FMath::Frac(P.SkinSeed * 5.31f)) : 0.45f;
				Dynamic->SetVectorParameterValue(TEXT("Iris Colour Secondary"), Primary * RingDeep * FLinearColor(1.0f + RingWarm, 1.0f, 1.0f - RingWarm));
				Dynamic->SetScalarParameterValue(TEXT("Iris Global Saturation"), bKin ? 1.0f : P.bOwnIris ? FMath::Clamp(0.4f + 0.6f * P.IrisStrength, 0.0f, 1.0f) : 1.0f);
			}
			else if (Dynamic)
			{
				Dynamic->SetVectorParameterValue(TEXT("IrisColour"), Linear(EyeColour));
				Dynamic->SetScalarParameterValue(TEXT("IrisAmount"), bKin ? 1.0f : P.bOwnIris ? FMath::Clamp(P.IrisStrength, 0.0f, 1.0f) : 0.0f);
				if (bLifeEye && EyeWanted == CreatorLifeEye.Get())
				{
					// A picked colour is the iris's own, whole. Without a pick the eyes stay as they were: the woman's eye picture is green, the man's
					// brown (sneed 2026-12-31: "are the eyes always brown? why did it change color"). Random people always have a colour of their own.
					constexpr int32 GreenEyes = 3;
					Dynamic->SetScalarParameterValue(TEXT("IrisAmount"), P.bOwnIris || P.bFemale ? 1.0f : 0.0f);
					Dynamic->SetVectorParameterValue(TEXT("IrisColour"), Linear(P.bOwnIris ? P.Iris : CreatorEyePalette[GreenEyes]));
					// The white is never brighter than the face around it allows: on deep skin the same white glows, and a real one is warmer there.
					const float EyeFace = FMath::SmoothStep(0.03f, 0.38f, Linear(P.Skin).GetLuminance());
					Dynamic->SetVectorParameterValue(TEXT("EyeWhite"), FMath::Lerp(FLinearColor(0.32f, 0.270f, 0.225f), FLinearColor(0.56f, 0.50f, 0.45f), EyeFace));
				}
				// An animal's iris fills the eye; its cornea is wide and shallow over it (docs/design/kin.md, Eyes).
				const FKinKind& Animal = Kins[FMath::Clamp(P.Kin.Kin, 0, KinCount - 1)];
				const float KinInner[3] = {P.Kin.EyesInner.R, P.Kin.EyesInner.G, P.Kin.EyesInner.B};
				Dynamic->SetScalarParameterValue(TEXT("EyeSeed"), P.SkinSeed);
				Dynamic->SetScalarParameterValue(TEXT("KinEye"), bKin ? 1.0f : 0.0f);
				Dynamic->SetScalarParameterValue(TEXT("IrisSize"), !bKin ? RaceIris : Animal.bPersonFace ? 1.24f : 1.95f);
				Dynamic->SetScalarParameterValue(TEXT("EyeDepth"), bKin ? 0.25f : 0.6f);
				Dynamic->SetScalarParameterValue(TEXT("EyeBulge"), bKin ? 0.2f : 0.35f);
				Dynamic->SetScalarParameterValue(TEXT("KinEyeWhite"), bKin && Animal.bPersonFace ? 1.0f : 0.0f);
				Dynamic->SetScalarParameterValue(TEXT("KinEyeLean"), bKin ? 0.10f : 0.0f);
				Dynamic->SetVectorParameterValue(TEXT("KinEyesInner"), Linear(KinInner));
				Dynamic->SetVectorParameterValue(TEXT("KinPupil"), FLinearColor(Animal.PupilHeight, Animal.PupilWidth, Animal.PupilNight));
			}
		}
		if (!bLiveFace)
		{
			Eyes.Show(*Mesh);
		}
		// Beast-Strain parts (cat ears, claws, the furred tail) only on that kind; the fur in the hair's colour, shaded.
		{
			const bool bBeast = P.Kind == ECreatorKind::Beast;
			const float Shade = P.FurShade;
			const float FurShaded[3] = {
				FMath::Clamp(Shade >= 0.0f ? FMath::Lerp(P.Hair[0], 0.95f, Shade * 0.6f) : P.Hair[0] * (1.0f + Shade * 0.6f), 0.0f, 1.0f),
				FMath::Clamp(Shade >= 0.0f ? FMath::Lerp(P.Hair[1], 0.85f, Shade * 0.6f) : P.Hair[1] * (1.0f + Shade * 0.6f), 0.0f, 1.0f),
				FMath::Clamp(Shade >= 0.0f ? FMath::Lerp(P.Hair[2], 0.72f, Shade * 0.6f) : P.Hair[2] * (1.0f + Shade * 0.6f), 0.0f, 1.0f)};
			const FLinearColor FurColour = Linear(P.bOwnFurColour ? P.Fur : FurShaded);
			const float Inner[3] = {FMath::Lerp(P.Skin[0], 0.92f, 0.45f), FMath::Lerp(P.Skin[1], 0.62f, 0.45f), FMath::Lerp(P.Skin[2], 0.62f, 0.45f)};
			for (int32 i = 0; i < Slots.Num(); ++i)
			{
				const FString Slot = Slots[i].ToString();
				const bool bFur = Slot.Contains(TEXT("CatFur"));
				const bool bInner = Slot.Contains(TEXT("CatEarInner"));
				if (!bFur && !bInner && !Slot.Contains(TEXT("CatClaw")))
				{
					continue;
				}
				Mesh->ShowMaterialSection(i, 0, bBeast, 0);
				if (bBeast && (bFur || bInner))
				{
					UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(i));
					if (!Dynamic)
					{
						Dynamic = Mesh->CreateDynamicMaterialInstance(i);
					}
					if (Dynamic)
					{
						Dynamic->SetVectorParameterValue(TEXT("Tint"), bFur ? FurColour : Linear(Inner));
					}
				}
			}
		}
		// -CreatorGroom=<GA_Hair_...>: strand hair (a MetaHuman groom fitted to this head) instead of the hair meshes.
		FString GroomName;
		const bool bGroom = FParse::Value(FCommandLine::Get(), TEXT("CreatorGroom="), GroomName) && !GroomName.IsEmpty();
		if (bGroom)
		{
			UGroomComponent* Existing = nullptr;
			TArray<UGroomComponent*> Grooms;
			Pawn.GetComponents(Grooms);
			for (UGroomComponent* Candidate : Grooms)
			{
				Existing = Candidate->GetFName() == TEXT("StrandHair") ? Candidate : Existing;
			}
			StrandHairAttach(Mesh, StrandHairFind(GroomName), Existing);
		}
		// Only the chosen hair style shows (none under strand hair).
		const int32 Style = bGroom || CreatorHairless(P) ? 0 : (P.HairStyle >= 0 ? P.HairStyle : (P.bFemale ? 1 : 5));
		const FCreatorHairStyle& Chosen = CreatorHairStyles[FMath::Clamp(Style, 0, CreatorHairStyleCount - 1)];
		const FString Wig = CreatorHairWig(Chosen, Slots);
		TArray<int32> WigSections;
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			const FString Slot = Slots[i].ToString();
			if (CreatorIsHairSlot(Slot))
			{
				const bool bShown = !Wig.IsEmpty() && Slot.Contains(Wig);
				Mesh->ShowMaterialSection(i, 0, bShown, 0);
				if (bShown)
				{
					WigSections.Add(i);
				}
			}
		}
		// Our own strand hair for that style on people near the camera (the wig further off): docs/design/hair-physics.md
		// "Near and far". The MetaHuman groom test above replaces it.
		if (UStrandHairSubsystem* Strands = Pawn.GetWorld() ? Pawn.GetWorld()->GetSubsystem<UStrandHairSubsystem>() : nullptr)
		{
			FString Base = Mesh->GetSkeletalMeshAsset() ? Mesh->GetSkeletalMeshAsset()->GetName() : FString();
			Base.RemoveFromStart(TEXT("SK_MH_"));
			Base = MakeHumanBaseOf(Base);  // the MetaHuman-layout head wears the base's grown hair
			// Under a drawn hat or helmet (or with -CreatorHairHat) the under-a-hat version: pressed flat above the brim, hanging below it.
			FStrandHairTint Tint;
			Tint.Ombre = P.HairOmbre;
			Tint.Streaks = P.HairStreaks;
			Tint.bDyed = P.bHairDyed;
			Tint.Dye = Linear(P.HairDye);
			Strands->Want(Mesh, Base, bGroom || !Chosen.Wigs ? FString() : FString(UTF8_TO_TCHAR(Chosen.Label)), HairColour, WigSections,
				Pawn.WearsDrawnHeadwear() || FParse::Param(FCommandLine::Get(), TEXT("CreatorHairHat")), Tint);
		}
		// The panel's colour is as seen (sRGB); the skin material takes it linear, as FSimPawnLooks::Skin is.
		const FLinearColor Skin = FLinearColor::FromSRGBColor((bKin ? P.Kin.Skin : FLinearColor(P.Skin[0], P.Skin[1], P.Skin[2])).ToFColor(false));
		Mesh->SetCustomPrimitiveDataVector3(PawnLooksSkinDataIndex, FVector(Skin.R, Skin.G, Skin.B));
		// Last, on the finished body: a harpy's legs and wings, an animal kin's coat and parts. Each does nothing when nothing changed.
		FHarpyLook Bird = P.Harpy;
		Bird.bOn = bHarpy;
		Pawn.SetHarpy(Bird);
		Pawn.SetKin(P.Kin, P.EarCover);
		Pawn.SetRace(bKin ? 0 : P.Race, Skin, P.EarCover, IsLifelikeOn() ? P.RaceFeatures : 1.0f, IsLifelikeOn() ? P.RaceFace : colony::RaceFaceWeights{});
	}

	/** The game's animation clips (assets/animations.json, made by the MakeHumanArt commandlet with -Clips): A_<name>. */
	void CreatorListClips(FCreatorState& State)
	{
		State.bClipsListed = true;
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		const FString Folder = TEXT("/Game/Rim3D/Generated/Animations");
		Registry.ScanPathsSynchronous({Folder}, true);
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(FName(*Folder), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			const FString Name = Asset.AssetName.ToString();
			if (Asset.AssetClassPath == UAnimSequence::StaticClass()->GetClassPathName() && Name.StartsWith(TEXT("A_")) && !Name.StartsWith(TEXT("A_SK_")))
			{
				// Animations/<clip>/A_<clip> (single clips) or Animations/<set>/<category>/A_<name> (sets).
				TArray<FString> Parts;
				Asset.PackagePath.ToString().Mid(Folder.Len() + 1).ParseIntoArray(Parts, TEXT("/"));
				State.Clips.Add(Asset.GetSoftObjectPath());
				FString Shown = Name.Mid(2);
				Shown.RemoveFromEnd(TEXT("_Anim"));
				State.ClipNames.Add(Shown);
				State.ClipCategories.Add(Parts.Num() >= 2 ? Parts.Last() : TEXT("Mocap"));
			}
		}
		// In order: category, then name.
		TArray<int32> Order;
		for (int32 i = 0; i < State.Clips.Num(); ++i)
		{
			Order.Add(i);
		}
		Order.Sort([&State](int32 A, int32 B)
		{
			return State.ClipCategories[A] != State.ClipCategories[B] ? State.ClipCategories[A] < State.ClipCategories[B] : State.ClipNames[A] < State.ClipNames[B];
		});
		TArray<FSoftObjectPath> Clips;
		TArray<FString> Names, Categories;
		for (const int32 i : Order)
		{
			Clips.Add(State.Clips[i]);
			Names.Add(State.ClipNames[i]);
			Categories.Add(State.ClipCategories[i]);
		}
		State.Clips = MoveTemp(Clips);
		State.ClipNames = MoveTemp(Names);
		State.ClipCategories = MoveTemp(Categories);
	}

	/** Plays a clip on a person's body (its mannequin, which every body follows), or stops it (Clip -1). */
	void CreatorPlay(FCreatorState& State, int32 Person, int32 Clip, ASimPawnActor* Pawn, bool bAlwaysLoop = false)
	{
		USimPawnAnimInstance* Anim = Pawn ? Pawn->GetAnim() : nullptr;
		if (!Anim)
		{
			return;
		}
		const int32 Before = State.Playing.Num();
		State.Playing.SetNum(State.People.Num());
		for (int32 i = Before; i < State.Playing.Num(); ++i)
		{
			State.Playing[i] = -1;
		}
		Anim->StopSlotAnimation(0.25f, FAnimSlotGroup::DefaultSlotName);
		State.Playing[Person] = -1;
		if (!State.Clips.IsValidIndex(Clip))
		{
			return;
		}
		if (UAnimSequence* Sequence = Cast<UAnimSequence>(State.Clips[Clip].TryLoad()))
		{
			Anim->PlaySlotAnimationAsDynamicMontage(Sequence, FAnimSlotGroup::DefaultSlotName, 0.25f, 0.25f, bAlwaysLoop ? 1.0f : State.ClipSpeed, State.bLoop || bAlwaysLoop ? 100000 : 1);
			State.Playing[Person] = Clip;
		}
	}

	/** Leather wings take the colours of the scales beside them, or of a race's own skin. */
	void CreatorMatchWings(FCreatorPerson& P)
	{
		if (P.Harpy.bOn && P.Harpy.bLeather)
		{
			P.Harpy = LeatherWingsFor(CreatorWingSkin(P), 0);
		}
	}

	/** Gender: the person's base (the woman's or the man's); its kind and sliders stay. */
	void CreatorSetGender(FCreatorPerson& P, bool bFemale, USimPawnSubsystem& Pawns)
	{
		P.bFemale = bFemale;
		P.HairStyle = -1;
		P.Harpy.bOn = P.Harpy.bOn && (bFemale || !P.Harpy.bBirdLegs) && (bFemale || P.Kind != ECreatorKind::Buteos);
		P.Kind = CreatorWomenOnly(P.Kind) && !bFemale ? ECreatorKind::Baseline : P.Kind;
		P.Looks.bFemale = bFemale;
		P.Looks.MakeHuman = bFemale ? TEXT("CreatorFemale") : TEXT("CreatorMale");
		Pawns.SetLooksOverride(P.Thing, P.Looks);
	}
}

void USmokeTestSubsystem::BuildCreatorPhases()
{
	const TSharedRef<FCreatorState> State = MakeShared<FCreatorState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto PawnsOf = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };

	FPhase Play;
	Play.Name = TEXT("creator");
	Play.WarmupSeconds = 6.0f;
	float Minutes = 240.0f;
	FParse::Value(FCommandLine::Get(), TEXT("CreatorMinutes="), Minutes);
	Play.MeasureSeconds = Minutes * 60.0f;
	Play.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		USimPawnSubsystem* Pawns = PawnsOf();
		if (!B || !Pawns)
		{
			Fail(TEXT("USimSubsystem or USimPawnSubsystem did not start"));
			return;
		}
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			for (const TCHAR* Command : {TEXT("sg.ShadowQuality 4"), TEXT("sg.GlobalIlluminationQuality 4"), TEXT("sg.ReflectionQuality 4"),
				TEXT("sg.PostProcessQuality 4"), TEXT("sg.TextureQuality 4"), TEXT("sg.EffectsQuality 4"), TEXT("sg.ShadingQuality 4"),
				TEXT("sg.AntiAliasingQuality 4"), TEXT("r.ScreenPercentage 100"), TEXT("r.AntiAliasingMethod 4"), TEXT("r.DynamicGlobalIlluminationMethod 1"),
				TEXT("r.ReflectionMethod 1"), TEXT("r.Lumen.ScreenProbeGather.DownsampleFactor 8"), TEXT("r.Shadow.Virtual.Enable 1"),
				TEXT("r.SSS.Quality 1"), TEXT("r.SSS.HalfRes 0"), TEXT("r.SSS.Checkerboard 1"), TEXT("r.ContactShadows 1"), TEXT("Pawns.FullDetail 20"),
				TEXT("Overseer.UI 0"), TEXT("DisableAllScreenMessages"), TEXT("r.SetRes 1920x1080w")})
			{
				PC->ConsoleCommand(Command);
			}
		}
		// The time of day: the morning sun lights them from the front, where the view starts (-CreatorHour= to change).
		float Hour = 7.5f;
		FParse::Value(FCommandLine::Get(), TEXT("CreatorHour="), Hour);
		for (const TPair<const TCHAR*, float>& Var : {TPair<const TCHAR*, float>(TEXT("Pawns.MetaHumans"), 1.0f), TPair<const TCHAR*, float>(TEXT("Sky.Hour"), Hour),
			TPair<const TCHAR*, float>(TEXT("Sky.DayOfYear"), 22.5f)})
		{
			if (IConsoleVariable* Found = IConsoleManager::Get().FindConsoleVariable(Var.Key))
			{
				Found->Set(Var.Value, ECVF_SetByCode);
			}
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 96;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(CreatorOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		B->StepOnce();
		State->Middle = B->GetSim()->stockpileCell().value_or(colony::CellPos{48, 48, 0});
		const colony::CellPos Middle = State->Middle;
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.category != colony::ThingCategory::Pawn && FMath::Abs(View.x - Middle.x) < 24.0f && FMath::Abs(View.y - Middle.y) < 24.0f)
			{
				B->Submit(colony::DestroyThingCommand{View.id});
			}
		}
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		for (int32 x = -24; x <= 24; ++x)
		{
			for (int32 y = -24; y <= 24; ++y)
			{
				Sim->plants().remove(colony::CellPos{Middle.x + x, Middle.y + y, 0});
			}
		}
		B->StepOnce();
		const colony::Snapshot& Snapshot = B->GetCurrentSnapshot();
		TArray<const colony::ThingView*> Colonists;
		for (const colony::ThingView& View : Snapshot.things)
		{
			if (View.category == colony::ThingCategory::Pawn && View.lifeStage < 0)
			{
				Colonists.Add(&View);
			}
		}
		Colonists.Sort([](const colony::ThingView& A, const colony::ThingView& Bv) { return A.id < Bv.id; });
		if (Colonists.Num() < 1)
		{
			Fail(TEXT("the Crashlanded start has no colonists"));
			return;
		}
		// A baseline woman and man, a woman imp and a man orcoid (gender and kind are chosen apart).
		const int32 Count = FMath::Min(4, Colonists.Num());
		const colony::DefDatabase* Defs = B->GetDefs().get();
		for (int32 i = 0; i < Colonists.Num(); ++i)
		{
			if (i >= Count)
			{
				B->Submit(colony::DestroyThingCommand{Colonists[i]->id});
				continue;
			}
			FCreatorPerson Person;
			Person.Thing = Colonists[i]->id;
			Person.bFemale = i == 0 || i == 2;
			// Random baseline humans from the creator's randomizer (seeded: -CreatorSeed=<n>, the same people every run).
			int32 Seed = 42;
			FParse::Value(FCommandLine::Get(), TEXT("CreatorSeed="), Seed);
			FRandomStream PersonRandom(Seed * 7919 + i * 104729);
			CreatorRandomize(Person, PersonRandom);
			CreatorOwnFace(Person, PersonRandom.GetCurrentSeed() & 0x7fffffff);
			Person.Looks = Colonists[i]->looks >= 0 ? USimPawnSubsystem::MakeLooks(Snapshot.looks[static_cast<size_t>(Colonists[i]->looks)], Defs) : FSimPawnLooks();
			Person.Looks.Height = 1.0f;
			Person.Looks.Skin = FLinearColor(Person.Skin[0], Person.Skin[1], Person.Skin[2]);
			CreatorSetGender(Person, Person.bFemale, *Pawns);
			State->People.Add(Person);
			const std::vector<colony::Entity> StartClothes = Sim->apparel().worn(Person.Thing);
			for (const colony::Entity Item : StartClothes)
			{
				std::string Error;
				Sim->apparel().takeOff(Person.Thing, Item, Error);
				B->Submit(colony::DestroyThingCommand{Item});
			}
			// -CreatorDressed: a set outfit per person (MakeHuman garments, docs/design/clothes-draw.md), the same every run
			// whatever the start rolled (a nudist would stay bare); otherwise bare skin.
			if (FParse::Param(FCommandLine::Get(), TEXT("CreatorDressed")))
			{
				static const char* const CreatorOutfits[4][3] = {{"Apparel_TShirt", "Apparel_Pants", "Apparel_Tuque"},
					{"Apparel_ButtonShirt", "Apparel_Pants", "Apparel_CowboyHat"}, {"Apparel_TShirt", "Apparel_Jacket", "Apparel_Pants"},
					{"Apparel_Tribalwear", "Apparel_Tuque", nullptr}};
				for (const char* const Piece : CreatorOutfits[i % 4])
				{
					if (!Piece)
					{
						continue;
					}
					std::string Error;
					const colony::Entity Item = Sim->apparel().make(Defs->idOf("Things", Piece), Defs->idOf("Things", "Cloth"), -1, Middle, &Error);
					if (Item == colony::kNoEntity || !Sim->apparel().putOn(Person.Thing, Item, Error))
					{
						UE_LOG(LogTemp, Warning, TEXT("creator: could not dress %d in %hs: %hs"), i, Piece, Error.c_str());
					}
				}
			}
			B->Submit(colony::DraftCommand{Person.Thing, true});
			B->Submit(colony::MoveOrderCommand{Person.Thing, colony::CellPos{Middle.x - 1, Middle.y + 6 - 3 + i * 2, 0}});
		}
		B->StepOnce();
		B->SetSpeed(1);
		// For pictures: -CreatorSelect=<0-2>, -CreatorWalk, -CreatorYaw=<degrees>, -CreatorDistance=<cm>.
		FParse::Value(FCommandLine::Get(), TEXT("CreatorSelect="), State->Selected);
		State->bWalk = FParse::Param(FCommandLine::Get(), TEXT("CreatorWalk"));
		FParse::Value(FCommandLine::Get(), TEXT("CreatorBlast="), State->BlastEvery);
		float Yaw = 0.0f;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorYaw="), Yaw))
		{
			State->CameraYaw += Yaw;
		}
		FParse::Value(FCommandLine::Get(), TEXT("CreatorFocusZ="), State->FocusOffset.Z);
		State->b4KSkin = !FParse::Param(FCommandLine::Get(), TEXT("Creator2K"));  // 4K by default (sneed 2026-11-23)
		// -CreatorFaceShape=Brow:1,HeadWidth:-1 (CreatorFaceShapes by morph name without "Shape", -1 .. 1) on everyone, for
		// pictures of the hair on a changed head (sneed 2026-11-25: high brows put skin through the hair).
		FString FaceShapeArg;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorFaceShape="), FaceShapeArg, false))
		{
			TArray<FString> FaceShapePairs;
			FaceShapeArg.ParseIntoArray(FaceShapePairs, TEXT(","));
			for (const FString& Pair : FaceShapePairs)
			{
				FString PartName;
				FString PartValue;
				if (!Pair.Split(TEXT(":"), &PartName, &PartValue))
				{
					continue;
				}
				for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
				{
					if (FString(CreatorFaceShapes[f].Morph).Equals(TEXT("Shape") + PartName, ESearchCase::IgnoreCase))
					{
						for (FCreatorPerson& FacePerson : State->People)
						{
							FacePerson.FaceShape[f] = FMath::Clamp(FCString::Atof(*PartValue), -1.0f, 1.0f);
						}
						UE_LOG(LogTemp, Display, TEXT("creator: face shape %s %s on everyone"), CreatorFaceShapes[f].Morph, *PartValue);
					}
				}
			}
		}
		// -CreatorJewels=0,3,7 (indices into CreatorJewels) for pictures; -CreatorMetal=<0-5>.
		FString JewelArg;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorJewels="), JewelArg, false))
		{
			int32 MetalArg = 0;
			FParse::Value(FCommandLine::Get(), TEXT("CreatorMetal="), MetalArg);
			TArray<FString> Items;
			JewelArg.ParseIntoArray(Items, TEXT(","));
			for (FCreatorPerson& Person : State->People)
			{
				for (const FString& Item : Items)
				{
					const int32 j = FCString::Atoi(*Item);
					if (j >= 0 && j < CreatorJewelCount)
					{
						Person.Jewels[j] = true;
						Person.Metal[j] = MetalArg;
					}
				}
			}
		}
		FString MarkArg;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorMark="), MarkArg, false))
		{
			// -CreatorMark=design:area[:size],design:area[:size]...
			TArray<FString> Items;
			MarkArg.ParseIntoArray(Items, TEXT(","));
			for (FCreatorPerson& Person : State->People)
			{
				for (int32 m = 0; m < FMath::Min(4, Items.Num()); ++m)
				{
					TArray<FString> Parts;
					Items[m].ParseIntoArray(Parts, TEXT(":"));
					if (Parts.Num() >= 2)
					{
						Person.Marks[m].bOn = true;
						Person.Marks[m].Design = FCString::Atoi(*Parts[0]);
						Person.Marks[m].Area = Parts[1];
						Person.Marks[m].Size = Parts.Num() > 2 ? FCString::Atof(*Parts[2]) : 14.0f;
						if (CreatorMarkKind(Person.Marks[m].Design) == 3)
						{
							Person.Marks[m].Colour[0] = 0.75f, Person.Marks[m].Colour[1] = 0.12f, Person.Marks[m].Colour[2] = 0.08f;
						}
					}
				}
			}
		}
		FString HairLabel;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorHair="), HairLabel))
		{
			for (int32 h = 0; h < CreatorHairStyleCount; ++h)
			{
				if (HairLabel == UTF8_TO_TCHAR(CreatorHairStyles[h].Label))
				{
					for (FCreatorPerson& Person : State->People)
					{
						Person.HairStyle = h;
					}
				}
			}
		}
		FString Face;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorFace="), Face))
		{
			for (int32 e = 0; e < static_cast<int32>(UE_ARRAY_COUNT(CreatorExpressions)); ++e)
			{
				if (Face == UTF8_TO_TCHAR(CreatorExpressions[e].Name) || (Face.IsNumeric() && FCString::Atoi(*Face) == e))  // by name or number
				{
					for (FCreatorPerson& Person : State->People)
					{
						Person.Expression = e;
						Person.bBlink = false;
					}
				}
			}
		}
		// -CreatorLiveFace=<emotion>[,talk] (facial capture, docs/design/faces-mocap.md) on everyone, and
		// -CreatorEthnicity=<number> (CreatorEthnicities; the last is mixed) for each person in turn from that one, for pictures.
		FString LiveArg;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorLiveFace="), LiveArg, false))
		{
			for (int32 e = 1; e < static_cast<int32>(UE_ARRAY_COUNT(CreatorLiveEmotions)); ++e)
			{
				if (LiveArg.StartsWith(UTF8_TO_TCHAR(CreatorLiveEmotions[e])))
				{
					for (FCreatorPerson& Person : State->People)
					{
						Person.LiveEmotion = e;
						Person.bLiveTalk = LiveArg.EndsWith(TEXT(",talk"));
					}
				}
			}
		}
		int32 EthnicityArg = -1;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorEthnicity="), EthnicityArg))
		{
			FRandomStream EthRandom(7);
			for (int32 i = 0; i < State->People.Num(); ++i)
			{
				CreatorSetEthnicity(State->People[i], (EthnicityArg + i) % (CreatorEthnicityMixed() + 1), [&EthRandom]() { return EthRandom.FRand(); }, false);
			}
		}
		FParse::Value(FCommandLine::Get(), TEXT("CreatorPitch="), State->CameraPitch);
		// -CreatorWet=<0-1> for everyone, for pictures.
		float WetArg = -1.0f;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorWet="), WetArg))
		{
			for (FCreatorPerson& Person : State->People)
			{
				Person.Wet = FMath::Clamp(WetArg, 0.0f, 1.0f);
			}
		}
		// -CreatorKind=<0-3> (Baseline, Imp, Orcoid, Beast-Strain) for everyone, for pictures.
		int32 KindArg = -1;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorKind="), KindArg) && KindArg >= 0 && KindArg < static_cast<int32>(UE_ARRAY_COUNT(CreatorKindNames)))
		{
			for (FCreatorPerson& Person : State->People)
			{
				CreatorSetKind(Person, static_cast<ECreatorKind>(KindArg));
			}
		}
		float Genital = 0.0f;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorGenital="), Genital))
		{
			for (FCreatorPerson& Person : State->People)
			{
				Person.Genital = Genital;
			}
		}
		int32 Pubic = -1;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorPubic="), Pubic))
		{
			for (FCreatorPerson& Person : State->People)
			{
				Person.Pubic = Pubic;
			}
		}
		FParse::Value(FCommandLine::Get(), TEXT("CreatorDistance="), State->CameraDistance);
		float Pigment = -1.0f;
		if (FParse::Value(FCommandLine::Get(), TEXT("CreatorPigment="), Pigment))
		{
			for (FCreatorPerson& Person : State->People)
			{
				Person.Pigment = Pigment;
			}
		}
	};
	Play.OnFrame = [=, this]()
	{
		USimSubsystem* B = Bridge();
		USimPawnSubsystem* Pawns = PawnsOf();
		if (!B || !Pawns || State->People.IsEmpty())
		{
			return;
		}
		// Once they stand in their row, a step towards +X: they face the view (which looks from +X).
		State->LegTime += GetWorld()->GetDeltaSeconds();
		if (!State->bFaced && PhaseTime > 3.0f)
		{
			State->bFaced = true;
			for (int32 i = 0; i < State->People.Num(); ++i)
			{
				B->Submit(colony::MoveOrderCommand{State->People[i].Thing, colony::CellPos{State->Middle.x, State->Middle.y + 6 - 3 + i * 2, 0}});
			}
		}
		// -CreatorPlay=<clip name>: everyone plays that clip once their bodies are there (for tests and pictures).
		if (!State->bClipsListed)
		{
			CreatorListClips(*State);
		}
		FString PlayName;
		if (State->bFaced && PhaseTime > 4.5f && !State->bAutoPlayed && FParse::Value(FCommandLine::Get(), TEXT("CreatorPlay="), PlayName))
		{
			const int32 Index = State->ClipNames.IndexOfByKey(PlayName);
			for (int32 i = 0; i < State->People.Num(); ++i)
			{
				CreatorPlay(*State, i, Index, Pawns->FindPawn(State->People[i].Thing));
			}
			while (State->Playing.Num() < State->People.Num()) { State->Playing.Add(-1); }  // -1: not playing
			State->bAutoPlayed = true;
			Notes.Add(FString::Printf(TEXT("creator: playing %s (%d clips)"), *PlayName, State->Clips.Num()));
		}
		// Standing: anyone not walking and not playing a clip breathes in a seamless idle; walking stops it.
		if (State->bClipsListed && State->bFaced && PhaseTime > 4.5f)
		{
			if (State->IdleClip < 0)
			{
				for (const TCHAR* Name : {TEXT("ProMeleeAxeUnarmedIdle"), TEXT("ProLongbowUnarmedIdle01"), TEXT("ActionAdventureIdle")})
				{
					State->IdleClip = State->IdleClip >= 0 ? State->IdleClip : State->ClipNames.IndexOfByKey(Name);
				}
			}
			while (State->Playing.Num() < State->People.Num()) { State->Playing.Add(-1); }
			for (int32 i = 0; i < State->People.Num() && State->IdleClip >= 0; ++i)
			{
				if (!State->bWalk && State->Playing[i] < 0)
				{
					CreatorPlay(*State, i, State->IdleClip, Pawns->FindPawn(State->People[i].Thing), true);
				}
				else if (State->bWalk && State->Playing[i] == State->IdleClip)
				{
					CreatorPlay(*State, i, -1, Pawns->FindPawn(State->People[i].Thing));
				}
			}
		}
		// -CreatorRecord=<seconds> with -CreatorPlay: every frame of the clip at a fixed 30 a second (creator/rec_0000.png ...).
		float PlayRecord = 0.0f;
		if (State->bAutoPlayed && !FParse::Param(FCommandLine::Get(), TEXT("CreatorDemo")) && !FParse::Param(FCommandLine::Get(), TEXT("CreatorSoftDemo")) &&
			!FParse::Param(FCommandLine::Get(), TEXT("CreatorHairDemo")) && FParse::Value(FCommandLine::Get(), TEXT("CreatorRecord="), PlayRecord)
			&& State->Recorded < FMath::RoundToInt32(PlayRecord * 30.0f))
		{
			if (State->Recorded == 0)
			{
				FApp::SetUseFixedTimeStep(true);
				FApp::SetFixedDeltaTime(1.0 / 30.0);
			}
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/creator") / FString::Printf(TEXT("rec_%04d.png"), State->Recorded++), false, false);
		}
		// Walking: back and forth along X, side by side, so the jiggle and the tail show.
		if (State->bWalk && State->LegTime > 4.0f)
		{
			State->LegTime = 0.0f;
			const int32 X = State->Leg % 2 == 0 ? -8 : 2;
			for (int32 i = 0; i < State->People.Num(); ++i)
			{
				B->Submit(colony::MoveOrderCommand{State->People[i].Thing, colony::CellPos{State->Middle.x + X, State->Middle.y + 6 - 3 + i * 2, 0}});
			}
			++State->Leg;
		}
		// -CreatorDemo: the sliders move by themselves on the woman (body, then into an imp), then they all walk; with
		// -CreatorRecord=<seconds> every frame is saved at a fixed 30 a second (creator/rec_0000.png ...).
		if (FParse::Param(FCommandLine::Get(), TEXT("CreatorDemo")) && PhaseTime > 4.5f && State->People.Num() >= 2)
		{
			float RecordSeconds = 0.0f;
			FParse::Value(FCommandLine::Get(), TEXT("CreatorRecord="), RecordSeconds);
			if (State->DemoTime < 0.0f)
			{
				State->DemoTime = 0.0f;
				if (RecordSeconds > 0.0f)
				{
					FApp::SetUseFixedTimeStep(true);
					FApp::SetFixedDeltaTime(1.0 / 30.0);
				}
			}
			State->DemoTime += GetWorld()->GetDeltaSeconds();
			const float T = State->DemoTime;
			FCreatorPerson& W = State->People[0];
			const auto Wave = [T](float From, float To) { return T < From || T > To ? 0.0f : FMath::Sin(PI * 2.0f * (T - From) / (To - From)); };
			// Body sliders on the woman, then her gender and kind changed: man, imp, orcoid, back to a woman orcoid; then all walk.
			State->Selected = T < 21.0f ? 0 : (T < 25.0f ? FMath::Min(2, State->People.Num() - 1) : FMath::Min(3, State->People.Num() - 1));
			State->CameraDistance = T < 21.0f ? 260.0f : 380.0f;
			State->CameraYaw = T < 21.0f ? 180.0f : 255.0f;
			if (T < 9.0f)
			{
				W.Weight = -0.2f + Wave(0.0f, 3.0f);
				W.Muscle = Wave(3.0f, 6.0f);
				W.Breasts = Wave(6.0f, 9.0f);
			}
			const int32 Step = T < 11.0f ? 0 : (T < 13.0f ? 1 : (T < 15.0f ? 2 : (T < 17.0f ? 3 : (T < 19.0f ? 4 : 5))));
			static const bool StepFemale[] = {true, false, false, false, true, true};
			static const ECreatorKind StepKind[] = {ECreatorKind::Baseline, ECreatorKind::Baseline, ECreatorKind::Imp, ECreatorKind::Orcoid,
				ECreatorKind::Orcoid, ECreatorKind::Orcoid};
			if (W.bFemale != StepFemale[Step])
			{
				CreatorSetGender(W, StepFemale[Step], *Pawns);
				CreatorSetKind(W, StepKind[Step]);
			}
			if (W.Kind != StepKind[Step])
			{
				CreatorSetKind(W, StepKind[Step]);
			}
			if (T > 20.0f && !State->bWalk)
			{
				State->bWalk = true;
				State->LegTime = 99.0f;
			}
			if (RecordSeconds > 0.0f && State->Recorded < FMath::RoundToInt32(RecordSeconds * 30.0f))
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/creator") / FString::Printf(TEXT("rec_%04d.png"), State->Recorded++), false, false);
			}
		}
		// -CreatorSoftDemo (docs/design/soft-body.md): the picked one stands still, close up, with a heavier soft body; slaps on
		// the belly and blasts with the soft parts on, then the same with them off, for a side-by-side judgement. With
		// -CreatorRecord=<seconds> every frame is saved at a fixed 30 a second (creator/rec_0000.png ...).
		if (FParse::Param(FCommandLine::Get(), TEXT("CreatorSoftDemo")) && PhaseTime > 4.5f && State->People.IsValidIndex(State->Selected))
		{
			float RecordSeconds = 0.0f;
			FParse::Value(FCommandLine::Get(), TEXT("CreatorRecord="), RecordSeconds);
			FCreatorPerson& W = State->People[State->Selected];
			if (State->SoftDemoT < 0.0f)
			{
				State->SoftDemoT = 0.0f;
				State->bWalk = false;
				State->BlastEvery = 0.0f;
				State->CameraDistance = 170.0f;
				State->CameraYaw = 215.0f;
				IConsoleManager::Get().FindConsoleVariable(TEXT("Pawns.SoftContact"))->Set(1);  // off by default until it looks right
				W.Weight = 0.6f;
				W.Muscle = -0.4f;
				if (RecordSeconds > 0.0f)
				{
					FApp::SetUseFixedTimeStep(true);
					FApp::SetFixedDeltaTime(1.0 / 30.0);
				}
			}
			State->SoftDemoT += GetWorld()->GetDeltaSeconds();
			// Soft parts on: slap 1.5 s, blast 4 s, slap 6.5 s, then a fist-sized ball presses into the belly (8-10.5 s), a
			// cheek (11-13.5 s) and a thigh (14-16.5 s); off from 17 s: slap 18 s, blast 20 s, the ball on the belly 21-23.5 s.
			static const float SoftTimes[] = {1.5f, 4.0f, 6.5f, 18.0f, 20.0f};
			static const bool SoftBlast[] = {false, true, false, false, true};
			W.bJiggle = State->SoftDemoT < 17.0f;
			{
				const float T = State->SoftDemoT;
				const int32 Press = T >= 8.0f && T < 10.5f ? 0 : (T >= 11.0f && T < 13.5f ? 1 : (T >= 14.0f && T < 16.5f ? 2 : (T >= 21.0f && T < 23.5f ? 0 : -1)));
				const float Start = Press < 0 ? 0.0f : (T >= 21.0f ? 21.0f : (Press == 0 ? 8.0f : (Press == 1 ? 11.0f : 14.0f)));
				CreatorSoftPress(*State, W, Pawns, Press, (T - Start) / 2.5f);
			}
			if (State->SoftDemoStep < static_cast<int32>(UE_ARRAY_COUNT(SoftTimes)) && State->SoftDemoT >= SoftTimes[State->SoftDemoStep])
			{
				(SoftBlast[State->SoftDemoStep] ? State->bBlastNow : State->bSlapNow) = true;
				UE_LOG(LogTemp, Display, TEXT("Soft body demo: %s at %.1f s, soft parts %s"), SoftBlast[State->SoftDemoStep] ? TEXT("blast") : TEXT("slap"),
					State->SoftDemoT, W.bJiggle ? TEXT("on") : TEXT("off"));
				++State->SoftDemoStep;
			}
			if (RecordSeconds > 0.0f && State->Recorded < FMath::RoundToInt32(RecordSeconds * 30.0f))
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/creator") / FString::Printf(TEXT("rec_%04d.png"), State->Recorded++), false, false);
			}
		}
		// -CreatorHairDemo (docs/design/hair-physics.md): the picked one, seen from behind, fights the air with long hair:
		// physics on (0-12 s), the same with the hair as animated (12-24 s), then on with the collision capsules drawn
		// (24-36 s). Pictures at set moments (creator/hair_NN_*.png); with -CreatorRecord=<seconds> every frame at 30 a second.
		if (FParse::Param(FCommandLine::Get(), TEXT("CreatorHairDemo")) && PhaseTime > 4.5f && State->bClipsListed && State->People.IsValidIndex(State->Selected))
		{
			float RecordSeconds = 0.0f;
			FParse::Value(FCommandLine::Get(), TEXT("CreatorRecord="), RecordSeconds);
			if (State->HairDemoT < 0.0f)
			{
				State->HairDemoT = 0.0f;
				State->bWalk = false;
				State->CameraDistance = 230.0f;
				State->CameraYaw = 30.0f;  // from behind, a little to her left
				State->CameraPitch = -8.0f;
				if (RecordSeconds > 0.0f)
				{
					FApp::SetUseFixedTimeStep(true);
					FApp::SetFixedDeltaTime(1.0 / 30.0);
				}
			}
			State->HairDemoT += GetWorld()->GetDeltaSeconds();
			const float T = State->HairDemoT;
			const int32 Part = T < 12.0f ? 0 : (T < 24.0f ? 1 : 2);
			// Looked up once (a lookup every frame makes the engine warn).
			static IConsoleVariable* const HairPhysicsVar = IConsoleManager::Get().FindConsoleVariable(TEXT("Pawns.HairPhysics"));
			static IConsoleVariable* const HairDebugVar = IConsoleManager::Get().FindConsoleVariable(TEXT("Pawns.HairDebug"));
			if (HairPhysicsVar && HairPhysicsVar->GetInt() != (Part == 1 ? 0 : 2))
			{
				HairPhysicsVar->Set(Part == 1 ? 0 : 2);
			}
			if (HairDebugVar && HairDebugVar->GetInt() != (Part == 2 ? 1 : 0))
			{
				HairDebugVar->Set(Part == 2 ? 1 : 0);
			}
			// Each part: shadowboxing (turns, punches, ducks), then sword swings (big arm and shoulder moves).
			static const float ClipTimes[] = {0.0f, 6.0f, 12.0f, 18.0f, 24.0f, 30.0f};
			static const TCHAR* const ClipNames[] = {TEXT("Shadowbox"), TEXT("SwordSwings"), TEXT("Shadowbox"), TEXT("SwordSwings"), TEXT("Shadowbox"), TEXT("SwordSwings")};
			if (State->HairDemoStep < static_cast<int32>(UE_ARRAY_COUNT(ClipTimes)) && T >= ClipTimes[State->HairDemoStep])
			{
				const int32 Clip = State->ClipNames.IndexOfByKey(FString(ClipNames[State->HairDemoStep]));
				while (State->Playing.Num() < State->People.Num()) { State->Playing.Add(-1); }
				CreatorPlay(*State, State->Selected, Clip, Pawns->FindPawn(State->People[State->Selected].Thing), true);
				UE_LOG(LogTemp, Display, TEXT("Hair demo: %s at %.1f s, hair physics %s"), ClipNames[State->HairDemoStep], T, Part == 1 ? TEXT("off") : TEXT("on"));
				++State->HairDemoStep;
			}
			static const float ShotTimes[] = {2.0f, 4.0f, 8.0f, 10.0f, 14.0f, 16.0f, 20.0f, 22.0f, 26.0f, 32.0f};
			bool bShotThisFrame = false;  // one screenshot request a frame: a later one replaces it, so the recording skips this frame
			if (State->HairDemoShot < static_cast<int32>(UE_ARRAY_COUNT(ShotTimes)) && T >= ShotTimes[State->HairDemoShot])
			{
				static const TCHAR* const PartNames[] = {TEXT("on"), TEXT("off"), TEXT("capsules")};
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/creator") /
					FString::Printf(TEXT("hair_%02d_%s.png"), State->HairDemoShot, PartNames[Part]), false, false);
				++State->HairDemoShot;
				bShotThisFrame = true;
			}
			if (const ASimPawnActor* Pawn = Pawns->FindPawn(State->People[State->Selected].Thing))
			{
				const USkeletalMeshComponent* Mesh = Pawn->GetMakeHumanMesh();
				if (UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
				{
					float Animated = 0.0f;
					State->HairDeepest[Part] = FMath::Max(State->HairDeepest[Part], Anim->TakeLargestHairPenetration(&Animated));
					State->HairAnimatedDeepest[Part] = FMath::Max(State->HairAnimatedDeepest[Part], Animated);
				}
			}
			if (!bShotThisFrame && RecordSeconds > 0.0f && State->Recorded < FMath::RoundToInt32(RecordSeconds * 30.0f))
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/creator") / FString::Printf(TEXT("rec_%04d.png"), State->Recorded++), false, false);
			}
		}
		// -CreatorStrandDemo (docs/design/hair-physics.md "Clothes"): the picked one's strand hair, close, from behind and from
		// the side, standing, aiming a rifle, swinging a sword, shadowboxing and walking, then aiming again with the hair's
		// collision shapes drawn (Pawns.StrandHairDebug). Each phase is 6 s: 3 s from behind, 3 s from the side, a picture
		// near the end of each (creator/strand_NN_<phase>_<view>.png). Add -CreatorDressed for clothes (person 2 wears a
		// T-shirt under a jacket). About 45 s.
		if (FParse::Param(FCommandLine::Get(), TEXT("CreatorStrandDemo")) && PhaseTime > 4.5f && State->bClipsListed && State->People.IsValidIndex(State->Selected))
		{
			static const TCHAR* const StrandPhases[] = {TEXT("idle"), TEXT("RifleAim"), TEXT("SwordSwings"), TEXT("Shadowbox"), TEXT("walk"), TEXT("shapes")};
			constexpr int32 NumStrandPhases = UE_ARRAY_COUNT(StrandPhases);
			if (State->StrandDemoT < 0.0f)
			{
				State->StrandDemoT = 0.0f;
				State->CameraDistance = 170.0f;
				State->CameraPitch = -10.0f;
				State->FocusOffset = FVector(0.0, 0.0, 30.0 * State->People[State->Selected].Height);  // the head and back
			}
			State->StrandDemoT += GetWorld()->GetDeltaSeconds();
			const float T = State->StrandDemoT;
			const int32 Phase = FMath::Min(FMath::FloorToInt32(T / 6.0f), NumStrandPhases);
			ASimPawnActor* Pawn = Pawns->FindPawn(State->People[State->Selected].Thing);
			static IConsoleVariable* const StrandDebugVar = IConsoleManager::Get().FindConsoleVariable(TEXT("Pawns.StrandHairDebug"));
			if (Phase != State->StrandDemoPhase && Phase < NumStrandPhases)
			{
				State->StrandDemoPhase = Phase;
				const FString Name = StrandPhases[Phase];
				State->bWalk = Name == TEXT("walk");
				while (State->Playing.Num() < State->People.Num()) { State->Playing.Add(-1); }
				const int32 Clip = Name == TEXT("shapes") ? State->ClipNames.IndexOfByKey(FString(TEXT("RifleAim"))) : State->ClipNames.IndexOfByKey(Name);
				CreatorPlay(*State, State->Selected, State->bWalk ? -1 : (Clip >= 0 ? Clip : State->IdleClip), Pawn, true);
				if (StrandDebugVar)
				{
					StrandDebugVar->Set(Name == TEXT("shapes") ? 1 : 0);
				}
				UE_LOG(LogTemp, Display, TEXT("Strand demo: %s at %.1f s"), *Name, T);
			}
			// Behind is the person's own back (they turn while walking and swinging), the side their left.
			const float Facing = Pawn ? static_cast<float>(Pawn->GetActorRotation().Yaw) : 0.0f;
			const bool bSide = FMath::Fmod(T, 6.0f) >= 3.0f;
			State->CameraYaw = Facing + (bSide ? 90.0f : 15.0f);
			// -CreatorStrandWalkPitch=<degrees> (e.g. -70): through the walk the view stops following her and looks down
			// at that pitch from a fixed side, so a turn shows whether the hair goes round the body or through it.
			float WalkPitch = 0.0f;
			if (Phase == 4 && FParse::Value(FCommandLine::Get(), TEXT("CreatorStrandWalkPitch="), WalkPitch))
			{
				if (State->StrandWalkYaw > 1000.0f)
				{
					State->StrandWalkYaw = Facing + 90.0f;
				}
				State->CameraYaw = State->StrandWalkYaw;
				State->CameraPitch = FMath::Clamp(WalkPitch, -85.0f, 0.0f);
				State->CameraDistance = 260.0f;
			}
			else if (Phase == 5 && State->StrandWalkYaw < 1000.0f)
			{
				State->StrandWalkYaw = 9999.0f;
				State->CameraPitch = -10.0f;
				State->CameraDistance = 170.0f;
			}
			if (Phase < NumStrandPhases && FMath::Fmod(T, 3.0f) >= 2.6f && State->StrandDemoShot == Phase * 2 + (bSide ? 1 : 0))
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/creator") /
					FString::Printf(TEXT("strand_%02d_%s_%s.png"), State->StrandDemoShot, StrandPhases[Phase], bSide ? TEXT("side") : TEXT("back")), false, false);
				++State->StrandDemoShot;
			}
			// -CreatorRecord=<any>: every other frame of the walk too (creator/strandwalk_NNNN.png), to see where the hair goes as
			// they turn.
			float StrandRecord = 0.0f;
			if (Phase == 4 && FParse::Value(FCommandLine::Get(), TEXT("CreatorRecord="), StrandRecord) && StrandRecord > 0.0f && FMath::Fmod(T, 3.0f) < 2.5f
				&& (State->Recorded++ % 2) == 0)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/creator") / FString::Printf(TEXT("strandwalk_%04d.png"), State->Recorded), false, false);
			}
			if (Phase >= NumStrandPhases && StrandDebugVar && StrandDebugVar->GetInt() != 0)
			{
				StrandDebugVar->Set(0);
			}
		}
		// Soft-body tests: a blast in front of the picked one (everyone feels it, less further away), or a slap on its belly.
		if (State->BlastEvery > 0.0f)
		{
			State->BlastTimer += GetWorld()->GetDeltaSeconds();
			if (State->BlastTimer >= State->BlastEvery)
			{
				State->BlastTimer = 0.0f;
				State->bBlastNow = true;
			}
		}
		if ((State->bBlastNow || State->bSlapNow) && State->People.IsValidIndex(State->Selected))
		{
			const ASimPawnActor* Picked = Pawns->FindPawn(State->People[State->Selected].Thing);
			const USkeletalMeshComponent* PickedMesh = Picked ? Picked->GetMakeHumanMesh() : nullptr;
			if (PickedMesh)
			{
				const FVector Forward = PickedMesh->GetOwner()->GetActorForwardVector();
				const FVector Blast = PickedMesh->GetComponentLocation() + Forward * 300.0f + FVector(0, 0, 60.0f);
				// The belly bone sits 7 cm inside the skin (mh_common.add_body_soft_bones), so this is on the skin.
				const bool bBellyBone = PickedMesh->GetBoneIndex(TEXT("belly")) != INDEX_NONE;
				const FVector Belly = bBellyBone ? PickedMesh->GetSocketLocation(TEXT("belly")) + Forward * 7.0f : PickedMesh->GetSocketLocation(TEXT("spine_01")) + Forward * 15.0f;
				for (const FCreatorPerson& Other : State->People)
				{
					const ASimPawnActor* Pawn = Pawns->FindPawn(Other.Thing);
					const USkeletalMeshComponent* Mesh = Pawn ? Pawn->GetMakeHumanMesh() : nullptr;
					UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
					if (!Anim)
					{
						continue;
					}
					if (State->bBlastNow)
					{
						Anim->AddBlastKick(Blast, 900.0f, 900.0f);
					}
					else if (Mesh == PickedMesh)
					{
						Anim->AddHitKick(Belly, -Forward * 300.0f + FVector(0, 0, 40.0f), 35.0f);
					}
				}
				if (State->bBlastNow)
				{
					++State->Blasts;
					UE_LOG(LogTemp, Display, TEXT("Soft body: blast %d at %s"), State->Blasts, *Blast.ToString());
				}
			}
			State->bBlastNow = State->bSlapNow = false;
		}
		for (FCreatorPerson& P : State->People)
		{
			P.FaceTime += GetWorld()->GetDeltaSeconds();
			if (P.FaceTime > P.NextBlink)
			{
				P.NextBlink = P.FaceTime + FMath::FRandRange(2.5f, 5.5f);
			}
			if (ASimPawnActor* Pawn = Pawns->FindPawn(P.Thing))
			{
				// The Face tab's facial capture test, else the creator's own expression.
				Pawn->SetLiveFace(P.LiveEmotion > 0, P.LiveEmotion > 0 ? FName(CreatorLiveEmotions[P.LiveEmotion]) : NAME_None, P.bLiveTalk);
				CreatorApply(P, *Pawn, State->b4KSkin);
				if (const USkeletalMeshComponent* Mesh = Pawn->GetMakeHumanMesh())
				{
					if (UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()))
					{
						State->LargestTailSwing = FMath::Max(State->LargestTailSwing, Anim->TakeLargestTailSwing());
						State->LargestJiggle = FMath::Max(State->LargestJiggle, Anim->TakeLargestJiggle());
						State->DeepestDent = FMath::Max(State->DeepestDent, Anim->TakeDeepestDent());
					}
				}
			}
		}
		// The free view round the picked one: middle mouse turns it, the wheel moves closer or further, right mouse drags the
		// point it looks at (as do WASD, Q and E), not while the mouse or keys are on the panel.
		APlayerController* ViewPC = GetWorld()->GetFirstPlayerController();
		const float Dt = GetWorld()->GetDeltaSeconds();
		if (ViewPC)
		{
			float MouseX = 0.0f;
			float MouseY = 0.0f;
			const bool bMouse = ViewPC->GetMousePosition(MouseX, MouseY);
			const FVector2D Mouse(MouseX, MouseY);
			const FVector2D Delta = bMouse && State->bHadMouse ? Mouse - State->LastMouse : FVector2D::ZeroVector;
			State->LastMouse = Mouse;
			State->bHadMouse = bMouse;
			const FRotator Look(0.0, State->CameraYaw, 0.0);
			if (!State->bUiWantsMouse)
			{
				if (ViewPC->IsInputKeyDown(EKeys::MiddleMouseButton))
				{
					State->CameraYaw += Delta.X * 0.3f;
					State->CameraPitch = FMath::Clamp(State->CameraPitch - Delta.Y * 0.3f, -85.0f, 85.0f);
				}
				if (ViewPC->IsInputKeyDown(EKeys::RightMouseButton))
				{
					const FVector Right = FRotationMatrix(Look).GetUnitAxis(EAxis::Y);
					State->FocusOffset += (-Right * Delta.X + FVector::UpVector * Delta.Y) * State->CameraDistance * 0.0015;
				}
				if (ViewPC->WasInputKeyJustPressed(EKeys::MouseScrollUp))
				{
					State->CameraDistance *= 0.87f;
				}
				if (ViewPC->WasInputKeyJustPressed(EKeys::MouseScrollDown))
				{
					State->CameraDistance /= 0.87f;
				}
				State->CameraDistance = FMath::Clamp(State->CameraDistance, 40.0f, 2500.0f);
			}
			if (!State->bUiWantsKeys)
			{
				const FVector Forward = Look.Vector();
				const FVector Right = FRotationMatrix(Look).GetUnitAxis(EAxis::Y);
				FVector Move = FVector::ZeroVector;
				Move += ViewPC->IsInputKeyDown(EKeys::W) ? Forward : FVector::ZeroVector;
				Move -= ViewPC->IsInputKeyDown(EKeys::S) ? Forward : FVector::ZeroVector;
				Move += ViewPC->IsInputKeyDown(EKeys::D) ? Right : FVector::ZeroVector;
				Move -= ViewPC->IsInputKeyDown(EKeys::A) ? Right : FVector::ZeroVector;
				Move += ViewPC->IsInputKeyDown(EKeys::E) ? FVector::UpVector : FVector::ZeroVector;
				Move -= ViewPC->IsInputKeyDown(EKeys::Q) ? FVector::UpVector : FVector::ZeroVector;
				State->FocusOffset += Move * FMath::Max(150.0f, State->CameraDistance) * Dt;
			}
		}
		FCreatorPerson& Sel = State->People[FMath::Clamp(State->Selected, 0, State->People.Num() - 1)];
		if (const ASimPawnActor* Pawn = Pawns->FindPawn(Sel.Thing))
		{
			const FVector Focus = Pawn->GetActorLocation() + FVector(0.0, 0.0, 100.0 * Sel.Height) + State->FocusOffset;
			const FRotator View(State->CameraPitch, State->CameraYaw, 0.0);
			ViewFrom(Focus - View.Vector() * State->CameraDistance, View);
		}
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			PC->bShowMouseCursor = true;
		}

		// The WEAPONS window's weapons, preview, fight demo and blood (CreatorWeapons.cpp).
		{
			TArray<ASimPawnActor*> CwPeople;
			for (const FCreatorPerson& Person : State->People)
			{
				CwPeople.Add(Pawns->FindPawn(Person.Thing));
			}
			CreatorWeapons::Tick(GetWorld(), CwPeople, State->Selected, GetWorld()->GetDeltaSeconds(), State->bWalk);
		}
		// The panel (-CreatorNoPanel: none, for pictures).
		if (FParse::Param(FCommandLine::Get(), TEXT("CreatorNoPanel")))
		{
			return;
		}
		const ImGui::FScopedContext ScopedContext;
		if (!ScopedContext)
		{
			return;
		}
		const ImGuiViewport* Viewport = ImGui::GetMainViewport();
		const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
		ImGui::GetStyle().FontScaleMain = 1.53f * Scale;  // larger than the other panels (sneed: x1.5, then 15% smaller)
		State->bUiWantsMouse = ImGui::GetIO().WantCaptureMouse;
		State->bUiWantsKeys = ImGui::GetIO().WantCaptureKeyboard;
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + 16.0f * Scale, Viewport->Pos.y + 16.0f * Scale), ImGuiCond_Once);
		ImGui::SetNextWindowBgAlpha(0.88f);
		// A look of its own: warm dark panel, rounded corners, copper accents (popped after End).
		const ImVec4 Copper(0.86f, 0.52f, 0.30f, 1.0f);
		const ImVec4 CopperDim(0.55f, 0.32f, 0.18f, 1.0f);
		const ImVec4 Panel(0.09f, 0.08f, 0.08f, 1.0f);
		const ImVec4 Field(0.20f, 0.16f, 0.14f, 1.0f);
		const ImVec4 FieldHover(0.30f, 0.23f, 0.19f, 1.0f);
		const ImGuiStyleVar Vars[] = {ImGuiStyleVar_WindowRounding, ImGuiStyleVar_FrameRounding, ImGuiStyleVar_GrabRounding, ImGuiStyleVar_TabRounding};
		for (const ImGuiStyleVar Var : Vars)
		{
			ImGui::PushStyleVar(Var, 7.0f * Scale);
		}
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * Scale, 12.0f * Scale));
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f * Scale, 5.0f * Scale));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(9.0f * Scale, 7.0f * Scale));
		ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 14.0f * Scale);
		const TPair<ImGuiCol, ImVec4> Colours[] = {
			{ImGuiCol_WindowBg, Panel}, {ImGuiCol_TitleBg, CopperDim}, {ImGuiCol_TitleBgActive, CopperDim}, {ImGuiCol_TitleBgCollapsed, CopperDim},
			{ImGuiCol_FrameBg, Field}, {ImGuiCol_FrameBgHovered, FieldHover}, {ImGuiCol_FrameBgActive, FieldHover},
			{ImGuiCol_SliderGrab, Copper}, {ImGuiCol_SliderGrabActive, ImVec4(1.0f, 0.68f, 0.45f, 1.0f)}, {ImGuiCol_CheckMark, Copper},
			{ImGuiCol_Button, Field}, {ImGuiCol_ButtonHovered, CopperDim}, {ImGuiCol_ButtonActive, Copper},
			{ImGuiCol_Tab, Field}, {ImGuiCol_TabHovered, CopperDim}, {ImGuiCol_TabSelected, CopperDim}, {ImGuiCol_TabSelectedOverline, Copper},
			{ImGuiCol_Header, Field}, {ImGuiCol_HeaderHovered, FieldHover}, {ImGuiCol_Separator, CopperDim}, {ImGuiCol_Border, CopperDim},
			{ImGuiCol_Text, ImVec4(0.95f, 0.91f, 0.86f, 1.0f)}, {ImGuiCol_TextDisabled, ImVec4(0.62f, 0.56f, 0.50f, 1.0f)}};
		for (const TPair<ImGuiCol, ImVec4>& Colour : Colours)
		{
			ImGui::PushStyleColor(Colour.Key, Colour.Value);
		}
		if (ImGui::Begin("CHARACTER CREATOR", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
		{
			for (int32 i = 0; i < State->People.Num(); ++i)
			{
				if (i > 0)
				{
					ImGui::SameLine();
				}
				if (ImGui::RadioButton(TCHAR_TO_UTF8(*FString::Printf(TEXT("%d##person"), i + 1)), State->Selected == i))
				{
					State->Selected = i;
				}
			}
			FCreatorPerson& P = State->People[FMath::Clamp(State->Selected, 0, State->People.Num() - 1)];
			ImGui::SameLine();
			ImGui::TextUnformatted(TCHAR_TO_UTF8(*P.Label(State->Selected)));
			if (ImGui::BeginTabBar("##creator"))
			{
				if (ImGui::BeginTabItem("Gender"))
				{
					if (ImGui::RadioButton("Woman", P.bFemale) && !P.bFemale)
					{
						CreatorSetGender(P, true, *Pawns);
						++State->BaseSwitches;
					}
					ImGui::SameLine();
					if (ImGui::RadioButton("Man", !P.bFemale) && P.bFemale)
					{
						CreatorSetGender(P, false, *Pawns);
						++State->BaseSwitches;
					}
					ImGui::SliderFloat(P.bFemale ? "More masculine" : "More feminine", &P.Sex, 0.0f, 1.0f, "%.2f");
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Kind"))
				{
					for (int32 k = 0; k < static_cast<int32>(UE_ARRAY_COUNT(CreatorKindNames)); ++k)
					{
						if (k % 2 == 1)
						{
							ImGui::SameLine(200.0f * Scale);  // two to a row: in one row the last ones fell off the panel
						}
						if (ImGui::RadioButton(CreatorKindNames[k], static_cast<int32>(P.Kind) == k))
						{
							if (CreatorWomenOnly(static_cast<ECreatorKind>(k)) && !P.bFemale)
							{
								CreatorSetGender(P, true, *Pawns);
								++State->BaseSwitches;
							}
							CreatorSetKind(P, static_cast<ECreatorKind>(k));
						}
					}
					// The races' new looks against the old ones (sneed 2026-12-23), for everyone in here at once.
					bool bRaceLooks = CreatorPeople::RaceLooksOn();
					if (ImGui::Checkbox("New race looks (untick for the old ones)", &bRaceLooks))
					{
						CreatorPeople::SetRaceLooksOn(bRaceLooks);
						for (FCreatorPerson& Person : State->People)
						{
							if (CreatorRaceOf(Person.Kind) > 0)
							{
								CreatorSetKind(Person, Person.Kind);
							}
						}
					}
					ImGui::SeparatorText(P.Race > 0 ? "Features (the old looks' own)" : "Features");
					ImGui::SliderFloat("Pointed ears", &P.ImpEars, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Imp face", &P.ImpFace, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Orc face", &P.OrcFace, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Orc build", &P.OrcBody, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Horns", &P.Horns, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Tusks", &P.Tusks, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Tail", &P.Tail, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Long pointed ears", &P.ElfEars, 0.0f, 1.0f, "%.2f");
					if (P.Kind == ECreatorKind::Drow)
					{
						ImGui::SeparatorText("Drow");
						if (ImGui::SliderFloat("Skin (light .. obsidian)", &P.DrowTone, 0.0f, 1.0f, "%.2f"))
						{
							CreatorDrowSkin(P);
						}
						ImGui::SliderFloat("Red of the eyes", &P.IrisStrength, 0.2f, 1.0f, "%.2f");
					}
					if (P.Harpy.bOn)
					{
						ImGui::SeparatorText("Wings");
						if (ImGui::Button("Others"))
						{
							P.Harpy = P.Harpy.bLeather ? LeatherWingsFor(P.Kin, FMath::Rand()) : (P.Harpy.bBirdLegs ? HarpyRandomLook(FMath::Rand(), CreatorNaturalHair(P)) : ButeosRandomLook(FMath::Rand(), CreatorNaturalHair(P)));
							P.Harpy.bOn = true;
						}
						if (!P.Harpy.bLeather)
						{
							ImGui::SameLine();
							if (ImGui::Button("Feathers like the hair"))
							{
								HarpyFeathersLikeHair(P.Harpy, CreatorNaturalHair(P), FMath::Rand());
							}
						}
						ImGui::Checkbox("Scaled leather wings", &P.Harpy.bLeather);
						if (P.bFemale)
						{
							ImGui::Checkbox("A bird's legs and talons", &P.Harpy.bBirdLegs);
						}
						for (const FHarpySlider& Slider : HarpySliders)
						{
							if (!HarpyShows(P.Harpy, Slider.Part))
							{
								continue;
							}
							ImGui::SliderFloat(TCHAR_TO_UTF8(Slider.Label), &(P.Harpy.*Slider.Value), Slider.Min, Slider.Max, "%.2f");
						}
						for (const FHarpyColour& Colour : HarpyColours)
						{
							if (!HarpyShows(P.Harpy, Colour.Part))
							{
								continue;
							}
							ImGui::ColorEdit3(TCHAR_TO_UTF8(P.Harpy.bLeather && Colour.LeatherLabel ? Colour.LeatherLabel : Colour.Label), &(P.Harpy.*Colour.Value).R);
						}
					}
					if (P.Kin.Kin > 0)
					{
						ImGui::SeparatorText(TCHAR_TO_UTF8(Kins[P.Kin.Kin].Label));
						for (int32 Coat = 0; Coat < KinColouringCount(P.Kin.Kin); ++Coat)
						{
							if (Coat > 0)
							{
								ImGui::SameLine();
							}
							if (ImGui::Button(TCHAR_TO_UTF8(KinColouringLabel(P.Kin.Kin, Coat))))
							{
								P.Kin = KinWithFace(KinColouring(P.Kin.Kin, Coat), P.Kin);
								CreatorMatchWings(P);
							}
						}
						if (ImGui::Button("Another coat"))
						{
							P.Kin = KinWithFace(KinRandomLook(P.Kin.Kin, FMath::Rand()), P.Kin);
							CreatorMatchWings(P);
						}
						ImGui::SameLine();
						if (ImGui::Button("Another face"))
						{
							KinRollFace(P.Kin, FMath::Rand());
						}
						ImGui::SameLine();
						if (ImGui::Button("The usual face"))
						{
							P.Kin = KinWithFace(P.Kin, FKinLook());
						}
						for (const FKinSlider& Slider : KinSliders)
						{
							if (!KinSliderShows(P.Kin.Kin, Slider))
							{
								continue;
							}
							ImGui::SliderFloat(TCHAR_TO_UTF8(Slider.Label), &(P.Kin.*Slider.Value), Slider.Min, Slider.Max, "%.2f");
						}
						for (const FKinColour& Colour : KinColours)
						{
							ImGui::ColorEdit3(TCHAR_TO_UTF8(Colour.Label), &(P.Kin.*Colour.Value).R);
						}
					}
					ImGui::SeparatorText("Headgear test");
					ImGui::RadioButton("No headgear", &P.EarCover, 0);
					ImGui::SameLine();
					ImGui::RadioButton("Ear tops covered", &P.EarCover, 1);
					ImGui::SameLine();
					ImGui::RadioButton("Ears covered", &P.EarCover, 2);
					if (P.Kind == ECreatorKind::Beast)
					{
						ImGui::SeparatorText("Fur (ears and tail)");
						ImGui::SliderFloat("Shade from hair", &P.FurShade, -1.0f, 1.0f, "%.2f");
						ImGui::Checkbox("Own fur colour", &P.bOwnFurColour);
						if (P.bOwnFurColour)
						{
							ImGui::ColorEdit3("Fur", P.Fur);
						}
					}
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Body"))
				{
					ImGui::SliderFloat("Height", &P.Height, 0.75f, 1.15f, "%.2f");
					ImGui::SliderFloat("Leg length", &P.LegLength, 0.9f, 1.15f, "%.2f");
					ImGui::SliderFloat("Arm length", &P.ArmLength, 0.9f, 1.12f, "%.2f");
					ImGui::SliderFloat("Older", &P.Older, 0.0f, 1.0f, "%.2f");
					bool bBuilds = CreatorPeople::BuildsOn();
					if (ImGui::Checkbox("New body builds (untick for the old bodies)", &bBuilds))
					{
						CreatorPeople::SetBuildsOn(bBuilds);
					}
					ImGui::SliderFloat("Thin / heavy / obese", &P.Weight, -1.0f, 2.0f, "%.2f");
					ImGui::SliderFloat("Soft / muscular / giant", &P.Muscle, -1.0f, 2.0f, "%.2f");
					for (const FCreatorBuildSlider& Slider : CreatorBuildSliders)
					{
						ImGui::SliderFloat(Slider.Label, &(P.*Slider.Value), -1.0f, 1.0f, "%.2f");
					}
					if (P.bFemale)
					{
						ImGui::SliderFloat("Breasts", &P.Breasts, -1.0f, 1.0f, "%.2f");
					}
					ImGui::SeparatorText("Build");
					for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
					{
						if (CreatorFaceShapes[f].bBody)
						{
							ImGui::SliderFloat(CreatorFaceShapes[f].Label, &P.FaceShape[f], -1.0f, 1.0f, "%.2f");
						}
					}
					if (ImGui::Button("Random build"))
					{
						CreatorRandomFace(P, []() { return FMath::FRand(); }, false, true);
					}
					ImGui::SeparatorText("Ethnicity");
					{
						const FString Now = P.Ethnicity < 0 ? FString(TEXT("None (the base's own)")) : CreatorPeople::EthnicityLabel(P.Ethnicity);
						if (ImGui::BeginCombo("People", TCHAR_TO_UTF8(*Now)))
						{
							for (int32 e = 0; e <= CreatorEthnicityMixed(); ++e)
							{
								if (ImGui::Selectable(TCHAR_TO_UTF8(*CreatorPeople::EthnicityLabel(e)), P.Ethnicity == e))
								{
									CreatorSetEthnicity(P, e, []() { return FMath::FRand(); }, false);
								}
							}
							ImGui::EndCombo();
						}
						ImGui::SliderFloat("African features", &P.EthAfrican, 0.0f, 1.0f, "%.2f");
						ImGui::SliderFloat("East Asian features", &P.EthAsian, 0.0f, 1.0f, "%.2f");
					}
					ImGui::SliderFloat(P.bFemale ? "Labia" : "Genitals", &P.Genital, -1.0f, 1.0f, "%.2f");
					if (P.bFemale)
					{
						bool bInnie = P.Innie > 0.5f;
						if (ImGui::Checkbox("Innie (inner lips tucked away)", &bInnie))
						{
							P.Innie = bInnie ? 1.0f : 0.0f;
						}
						bool bThick = P.LabiaThick > 0.5f;
						if (ImGui::Checkbox("Thicker outer lips", &bThick))
						{
							P.LabiaThick = bThick ? 1.0f : 0.0f;
						}
					}
					ImGui::Checkbox("Jiggle (off: soft parts stay as animated)", &P.bJiggle);
					if (P.bFemale)
					{
						ImGui::SliderFloat("Breast jiggle", &P.BreastJiggle, 0.0f, 1.0f, "%.2f");
					}
					// Soft body step 1: the body's softness follows thin/heavy, soft/muscular and older.
					ImGui::Text("Flesh softness %.2f (from the body sliders)", 0.5f + 0.4f * P.Weight - 0.3f * P.Muscle + 0.1f * P.Older);
					if (ImGui::Button("Slap belly"))
					{
						State->bSlapNow = true;
					}
					ImGui::SameLine();
					if (ImGui::Button("Blast nearby"))
					{
						State->bBlastNow = true;
					}
					if (ImGui::Button("Random person"))
					{
						FRandomStream R(FPlatformTime::Cycles());
						CreatorRandomize(P, R);
						CreatorOwnFace(P, R.GetCurrentSeed() & 0x7fffffff);
						CreatorRollBuild(P, R.GetCurrentSeed());
					}
					ImGui::SameLine();
					if (ImGui::Button("Random body"))
					{
						FRandomStream R(FPlatformTime::Cycles());
						P.Height = R.FRandRange(0.85f, 1.1f);
						P.Sex = R.FRandRange(0.0f, 0.3f);
						P.Older = R.FRand() < 0.3f ? R.FRandRange(0.2f, 1.0f) : 0.0f;
						P.Weight = R.FRandRange(-0.8f, 0.8f);
						P.Muscle = R.FRandRange(-0.6f, 0.8f);
						P.Breasts = R.FRandRange(-0.8f, 0.8f);
						CreatorRollBuild(P, R.GetCurrentSeed());
					}
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Face"))
				{
					ImGui::SeparatorText("Shape");
					for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
					{
						if (!CreatorFaceShapes[f].bBody)
						{
							ImGui::SliderFloat(CreatorFaceShapes[f].Label, &P.FaceShape[f], -1.0f, 1.0f, "%.2f");
						}
					}
					if (ImGui::Button("Random face"))
					{
						CreatorRandomFace(P, []() { return FMath::FRand(); }, true, false);
						CreatorOwnFace(P, FMath::RandRange(1, 0x7ffffff));
					}
					ImGui::SameLine();
					if (ImGui::Button("Average face"))
					{
						for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
						{
							P.FaceShape[f] = CreatorFaceShapes[f].bBody ? P.FaceShape[f] : 0.0f;
						}
						P.RealFace = {};
					}
					ImGui::SeparatorText("Facial capture (live face)");
					if (ImGui::BeginCombo("Emotion", CreatorLiveEmotions[FMath::Clamp(P.LiveEmotion, 0, 8)]))
					{
						for (int32 e = 0; e < static_cast<int32>(UE_ARRAY_COUNT(CreatorLiveEmotions)); ++e)
						{
							if (ImGui::Selectable(CreatorLiveEmotions[e], P.LiveEmotion == e))
							{
								P.LiveEmotion = e;
							}
						}
						ImGui::EndCombo();
					}
					ImGui::SameLine();
					ImGui::Checkbox("Talking##live", &P.bLiveTalk);
					ImGui::SeparatorText("Expression");
					for (int32 e = 0; e < static_cast<int32>(UE_ARRAY_COUNT(CreatorExpressions)); ++e)
					{
						if (e % 4 != 0)
						{
							ImGui::SameLine();
						}
						if (ImGui::RadioButton(CreatorExpressions[e].Name, P.Expression == e))
						{
							P.Expression = e;
						}
					}
					ImGui::SliderFloat("Strength", &P.ExpressionStrength, 0.0f, 1.5f, "%.2f");
					ImGui::Checkbox("Blink", &P.bBlink);
					ImGui::SameLine();
					ImGui::Checkbox("Talk", &P.bTalk);
					if (ImGui::CollapsingHeader("Face units (fine tuning)"))
					{
						for (int32 u = 0; u < CreatorUnitCount; ++u)
						{
							ImGui::SliderFloat(TCHAR_TO_UTF8(CreatorUnits[u]), &P.Units[u], 0.0f, 1.0f, "%.2f");
						}
						if (ImGui::Button("Clear units"))
						{
							for (float& Unit : P.Units)
							{
								Unit = 0.0f;
							}
						}
					}
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Markings"))
				{
					const TMap<FString, FCreatorArea>& Areas = CreatorAreas(P.Looks.MakeHuman);
					if (Areas.IsEmpty())
					{
						ImGui::TextDisabled("No body areas for this base (rebuild it with mh_creator.py)");
					}
					TArray<FString> AreaNames;
					Areas.GetKeys(AreaNames);
					AreaNames.Sort();
					for (int32 m = 0; m < 4; ++m)
					{
						FCreatorMark& Mark = P.Marks[m];
						ImGui::PushID(m);
						ImGui::SeparatorText(TCHAR_TO_UTF8(*FString::Printf(TEXT("Mark %d"), m + 1)));
						ImGui::Checkbox("On", &Mark.bOn);
						if (Mark.bOn)
						{
							ImGui::SameLine();
							ImGui::SetNextItemWidth(220.0f * Scale);
							ImGui::Combo("Design", &Mark.Design, CreatorMarkNames, 16);
							int32 AreaIndex = FMath::Max(0, AreaNames.IndexOfByKey(Mark.Area));
							TArray<FTCHARToUTF8> Utf8;
							TArray<const char*> Items;
							for (const FString& Name : AreaNames)
							{
								Utf8.Emplace(*Name);
							}
							for (const FTCHARToUTF8& Item : Utf8)
							{
								Items.Add(Item.Get());
							}
							if (!Items.IsEmpty() && ImGui::Combo("Where", &AreaIndex, Items.GetData(), Items.Num()))
							{
								Mark.Area = AreaNames[AreaIndex];
							}
							ImGui::SliderFloat("Size (cm)", &Mark.Size, 3.0f, 40.0f, "%.0f");
							ImGui::SliderFloat("Turn", &Mark.Angle, -180.0f, 180.0f, "%.0f");
							ImGui::SliderFloat("Strength", &Mark.Opacity, 0.0f, 1.0f, "%.2f");
							if (CreatorMarkKind(Mark.Design) == 0 || CreatorMarkKind(Mark.Design) == 3)
							{
								ImGui::ColorEdit3(CreatorMarkKind(Mark.Design) == 0 ? "Ink" : "Paint", Mark.Colour);
							}
						}
						ImGui::PopID();
					}
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Jewellery"))
				{
					for (int32 j = 0; j < CreatorJewelCount; ++j)
					{
						ImGui::PushID(j);
						ImGui::Checkbox(CreatorJewels[j].Label, &P.Jewels[j]);
						if (P.Jewels[j])
						{
							ImGui::SameLine(260.0f * Scale);
							ImGui::SetNextItemWidth(140.0f * Scale);
							ImGui::Combo("##metal", &P.Metal[j], CreatorMetalNames, UE_ARRAY_COUNT(CreatorMetalNames));
						}
						ImGui::PopID();
					}
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Hair and skin"))
				{
					ImGui::SliderFloat("Wet (rain, swimming)", &P.Wet, 0.0f, 1.0f, "%.2f");
					ImGui::SeparatorText("Hair");
					{
						const int32 Current = P.HairStyle >= 0 ? P.HairStyle : (P.bFemale ? 1 : 5);
						int32 Shown = 0;
						for (int32 h = 0; h < CreatorHairStyleCount; ++h)
						{
							// Every style the base can draw (sneed 2026-12-10: all the MetaHuman hairs for everyone).
							const ASimPawnActor* Pawn = Pawns->FindPawn(P.Thing);
							if (CreatorHairStyles[h].Wigs && Pawn && Pawn->GetMakeHumanMesh() &&
								CreatorHairWig(CreatorHairStyles[h], Pawn->GetMakeHumanMesh()->GetMaterialSlotNames()).IsEmpty())
							{
								continue;
							}
							if (Shown++ % 5 != 0)
							{
								ImGui::SameLine();
							}
							if (ImGui::RadioButton(CreatorHairStyles[h].Label, Current == h))
							{
								P.HairStyle = h;
							}
						}
					}
					ImGui::ColorEdit3("Hair colour", P.Hair);
					ImGui::SeparatorText("Eyes");
					ImGui::Checkbox("Own iris colour", &P.bOwnIris);
					if (P.bOwnIris)
					{
						ImGui::ColorEdit3("Iris", P.Iris);
						ImGui::SliderFloat("Iris strength", &P.IrisStrength, 0.2f, 1.0f, "%.2f");
					}
					ImGui::SeparatorText("Pubic hair");
					bool bPubic = P.Pubic != 0;
					if (ImGui::Checkbox("Pubic hair", &bPubic))
					{
						P.Pubic = bPubic ? 1 : 0;
					}
					ImGui::SameLine();
					ImGui::Checkbox("Shaved (stubble)", &P.bShaved);
					ImGui::SliderFloat("Coverage", &P.PubicCoverage, 0.3f, 1.0f, "%.2f");
					ImGui::SliderFloat("Density", &P.PubicDensity, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Length (trimmed .. natural)", &P.PubicLength, 0.35f, 1.0f, "%.2f");
					ImGui::SliderFloat("Straight .. curly", &P.PubicCurl, 0.0f, 1.0f, "%.2f");
					ImGui::Checkbox("Own pubic hair colour", &P.bOwnPubicColour);
					if (P.bOwnPubicColour)
					{
						ImGui::ColorEdit3("Pubic hair colour", P.PubicHair);
					}
					else
					{
						ImGui::TextUnformatted("(a little darker than the hair)");
					}
					ImGui::SeparatorText("Skin");
					if (P.Kind == ECreatorKind::Drow)
					{
						if (ImGui::SliderFloat("Drow skin (light .. obsidian)", &P.DrowTone, 0.0f, 1.0f, "%.2f"))
						{
							CreatorDrowSkin(P);
						}
					}
					else
					{
						ImGui::ColorEdit3("Skin", P.Skin);
					}
					ImGui::SliderFloat("Areola and genital pigment", &P.Pigment, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Shadow under the lip", &P.ChinShadow, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Freckles", &P.Freckles, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Moles", &P.Moles, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Veins", &P.Veins, 0.0f, 1.0f, "%.2f");
					float ArmHair = CreatorBodyHair(P);
					if (ImGui::SliderFloat("Arm and leg hair", &ArmHair, 0.0f, 1.0f, "%.2f"))
					{
						P.BodyHair = ArmHair;
					}
					ImGui::SliderFloat("Rosy skin", &P.Flush, 0.0f, 1.0f, "%.2f");
					ImGui::SliderFloat("Dirt under the nails", &P.NailDirt, 0.0f, 1.0f, "%.2f");
					if (ImGui::Button("Random skin tone"))
					{
						// Mostly fair, sometimes tanned, never dark (as CreatorRandomize; the colour picker still goes anywhere).
						const float Tone = FMath::Pow(FRandomStream(FPlatformTime::Cycles()).FRand(), 3.0f);
						CreatorSetSkin(P, FMath::Lerp(0.96f, 0.80f, Tone), FMath::Lerp(0.86f, 0.62f, Tone), FMath::Lerp(0.80f, 0.50f, Tone));
					}
					ImGui::EndTabItem();
				}
				ImGui::EndTabBar();
			}
			ImGui::Separator();
			ImGui::Checkbox("Walk back and forth", &State->bWalk);
			ImGui::SameLine();
			ImGui::Checkbox("4K skin", &State->b4KSkin);
			ImGui::SeparatorText("View");
			ImGui::TextDisabled("middle mouse turn, wheel zoom, right mouse or WASD/QE move");
			if (ImGui::Button("Reset view"))
			{
				State->CameraYaw = 180.0f;
				State->CameraPitch = -8.0f;
				State->CameraDistance = 420.0f;
				State->FocusOffset = FVector::ZeroVector;
			}
		}
		ImGui::End();
		// The animation panel, on the right: a clip on the picked person (or everyone), looped or once, at a speed.
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x - 16.0f * Scale, Viewport->Pos.y + 16.0f * Scale), ImGuiCond_Once, ImVec2(1.0f, 0.0f));
		ImGui::SetNextWindowBgAlpha(0.88f);
		if (ImGui::Begin("ANIMATIONS", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
		{
			while (State->Playing.Num() < State->People.Num()) { State->Playing.Add(-1); }  // -1: not playing
			if (State->Clips.IsEmpty())
			{
				ImGui::TextDisabled("No clips yet: run the MakeHumanArt commandlet with -Clips");
			}
			// Grouped by category (folded), with a search box that shows every match unfolded.
			ImGui::SetNextItemWidth(300.0f * Scale);
			ImGui::InputTextWithHint("##filter", "search", State->ClipFilter, sizeof(State->ClipFilter));
			const FString Filter = UTF8_TO_TCHAR(State->ClipFilter);
			int32 Picked = -1;
			ImGui::BeginChild("##clips", ImVec2(320.0f * Scale, 520.0f * Scale), ImGuiChildFlags_Borders);
			for (int32 c = 0; c < State->Clips.Num();)
			{
				const FString Category = State->ClipCategories[c];
				int32 End = c;
				while (End < State->Clips.Num() && State->ClipCategories[End] == Category)
				{
					++End;
				}
				const bool bOpen = !Filter.IsEmpty() || ImGui::CollapsingHeader(TCHAR_TO_UTF8(*FString::Printf(TEXT("%s (%d)"), *Category, End - c)));
				if (bOpen)
				{
					for (int32 i = c; i < End; ++i)
					{
						if (!Filter.IsEmpty() && !State->ClipNames[i].Contains(Filter) && !Category.Contains(Filter))
						{
							continue;
						}
						if (ImGui::Selectable(TCHAR_TO_UTF8(*State->ClipNames[i]), State->Clip == i))
						{
							State->Clip = i;
							Picked = i;
						}
					}
				}
				c = End;
			}
			ImGui::EndChild();
			ImGui::SeparatorText("Play");
			ImGui::Checkbox("Loop", &State->bLoop);
			ImGui::SameLine();
			ImGui::Checkbox("Everyone", &State->bEveryone);
			ImGui::SliderFloat("Speed", &State->ClipSpeed, 0.25f, 2.0f, "%.2f");
			const auto Apply = [&](int32 ClipIndex)
			{
				for (int32 i = 0; i < State->People.Num(); ++i)
				{
					if (State->bEveryone || i == State->Selected)
					{
						CreatorPlay(*State, i, ClipIndex, Pawns->FindPawn(State->People[i].Thing));
					}
				}
			};
			// Picking another clip while one plays switches to it straight away.
			const int32 Current = State->Playing.IsValidIndex(State->Selected) ? State->Playing[State->Selected] : -1;
			if (Picked >= 0 && Current >= 0 && Current != State->IdleClip)
			{
				Apply(Picked);
			}
			if (ImGui::Button("Play"))
			{
				State->bWalk = false;  // standing still while they act it out
				Apply(State->Clip);
			}
			ImGui::SameLine();
			if (ImGui::Button("Stop"))
			{
				Apply(-1);  // back to the breathing idle (the tick starts it)
			}
			const int32 Now = State->Playing.IsValidIndex(State->Selected) ? State->Playing[State->Selected] : -1;
			ImGui::TextDisabled("%s", Now >= 0 && Now != State->IdleClip ? TCHAR_TO_UTF8(*(TEXT("Playing: ") + State->ClipNames[Now])) : "Standing (breathing idle)");
		}
		ImGui::End();
		CreatorWeapons::DrawWindow(Scale);
		ImGui::PopStyleColor(UE_ARRAY_COUNT(Colours));
		ImGui::PopStyleVar(UE_ARRAY_COUNT(Vars) + 4);
		++State->PanelFrames;
	};
	Play.Verify = [=, this]()
	{
		Notes.Add(FString::Printf(TEXT("creator: %d people, panel drawn %d frames, tail swung up to %.0f degrees, soft tissue up to %.1f cm, skin dents up to %.1f cm, ball pressing the skin %d frames"), State->People.Num(),
			State->PanelFrames, State->LargestTailSwing, State->LargestJiggle, State->DeepestDent, State->SoftPressFrames));
		for (int32 i = 0; i < State->People.Num(); ++i)
		{
			Notes.Add(FString::Printf(TEXT("creator: %s"), *State->People[i].Label(i)));
		}
		if (State->HairDemoT >= 0.0f)
		{
			static const TCHAR* const PartNames[] = {TEXT("physics on"), TEXT("as animated (measured with physics off: none)"), TEXT("physics on, capsules drawn")};
			for (int32 p = 0; p < 3; ++p)
			{
				Notes.Add(FString::Printf(TEXT("creator hair demo, %s: hair up to %.1f cm into the body; as animated it would have gone %.1f cm in"),
					PartNames[p], State->HairDeepest[p], State->HairAnimatedDeepest[p]));
			}
		}
	};
	Phases.Add(MoveTemp(Play));
}

// ---------------------------------------------------------------------------------------------------------------
// The randomizer for other scenes (CreatorPeople.h).

namespace
{
	FCreatorPerson CreatorPeopleMake(int32 Seed, bool bFemale)
	{
		FCreatorPerson Person;
		Person.bFemale = bFemale;
		if (Seed >= 0) // a negative seed is the creator's untouched base person (DefaultLooks): the gun range's woman
		{
			FRandomStream Random(Seed);
			CreatorRandomize(Person, Random);
		}
		Person.Harpy = HarpyRandomLook(Seed, CreatorNaturalHair(Person));  // the harpy she would be; only a look that says harpy=1 turns it on
		Person.Looks.bFemale = bFemale;
		Person.Looks.MakeHuman = bFemale ? TEXT("CreatorFemale") : TEXT("CreatorMale");
		return Person;
	}
}

FSimPawnLooks CreatorPeople::RandomLooks(int32 Seed, bool bFemale, const FSimPawnLooks& From)
{
	const FCreatorPerson Person = CreatorPeopleMake(Seed, bFemale);
	FSimPawnLooks Looks = From;
	Looks.bFemale = bFemale;
	Looks.MakeHuman = Person.Looks.MakeHuman;
	Looks.Height = 1.0f;
	Looks.Skin = FLinearColor(Person.Skin[0], Person.Skin[1], Person.Skin[2]);
	return Looks;
}

FSimPawnLooks CreatorPeople::DefaultLooks(bool bFemale, const FSimPawnLooks& From)
{
	const FCreatorPerson Person;
	FSimPawnLooks Looks = From;
	Looks.bFemale = bFemale;
	Looks.MakeHuman = bFemale ? TEXT("CreatorFemale") : TEXT("CreatorMale");
	Looks.Height = 1.0f;
	Looks.Skin = FLinearColor(Person.Skin[0], Person.Skin[1], Person.Skin[2]);
	return Looks;
}

namespace
{
	/** Whether the people the game and the colony creator dress wear the 4K skin (Pawns.Skin4K, on by default; sneed
	 *  2026-11-23). These applies passed "2K", so every look applied put the 2K skin back over the 4K one the pawn had just
	 *  been given (sneed 2026-11-25: "the colony maker make humans are all 4k textures?"). */
	bool CreatorPeopleWant4K()
	{
		static IConsoleVariable* Skin4K = IConsoleManager::Get().FindConsoleVariable(TEXT("Pawns.Skin4K"));
		return !Skin4K || Skin4K->GetInt() != 0;
	}
}

bool CreatorPeople::BuildsOn()
{
	return GCreatorBodyBuilds.GetValueOnGameThread() != 0;
}

void CreatorPeople::SetBuildsOn(bool bOn)
{
	GCreatorBodyBuilds.AsVariable()->Set(bOn ? 1 : 0, ECVF_SetByCode);
}

bool CreatorPeople::RaceLooksOn()
{
	return GCreatorRaceLooks.GetValueOnGameThread() != 0;
}

void CreatorPeople::SetRaceLooksOn(bool bOn)
{
	GCreatorRaceLooks.AsVariable()->Set(bOn ? 1 : 0, ECVF_SetByCode);
}

bool CreatorPeople::ApplyDefault(bool bFemale, ASimPawnActor& Pawn)
{
	FCreatorPerson Person;
	Person.bFemale = bFemale;
	Person.Looks.bFemale = bFemale;
	Person.Looks.MakeHuman = bFemale ? TEXT("CreatorFemale") : TEXT("CreatorMale");
	if (!Pawn.GetMakeHumanMesh() || Pawn.GetLooks().MakeHuman != Person.Looks.MakeHuman)
	{
		return false;
	}
	Person.bBlink = false;
	CreatorApply(Person, Pawn, CreatorPeopleWant4K());
	return true;
}

bool CreatorPeople::ApplyRandom(int32 Seed, bool bFemale, ASimPawnActor& Pawn)
{
	FCreatorPerson Person = CreatorPeopleMake(Seed, bFemale);
	if (!Pawn.GetMakeHumanMesh() || Pawn.GetLooks().MakeHuman != Person.Looks.MakeHuman)
	{
		return false;
	}
	Person.bBlink = false;
	CreatorOwnFace(Person, Seed);
	CreatorApply(Person, Pawn, CreatorPeopleWant4K());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------
// The character screen's looks (CreatorPeople::FLook, docs/design/new-game.md).

namespace
{
	/** A look's real face: its own number's, or the picked preset (blended with a second one), at the picked strength. */
	colony::RealFaceWeights CreatorLookFace(FCreatorPerson& P, const CreatorPeople::FLook& Look)
	{
		const colony::RealFaceRules& Rules = LifelikePeople::Faces();
		const std::vector<colony::RealFacePreset>& Presets = Rules.presets[Look.bFemale ? 0 : 1];
		const std::vector<colony::RaceFacePreset>& Theirs = LifelikePeople::Race(P.Race).presets[Look.bFemale ? 0 : 1];
		const int32 Choices = static_cast<int32>(Theirs.empty() ? Presets.size() : Theirs.size());
		const auto Picked = [&Look, Choices](const TCHAR* Key)
		{
			const int32 Index = FMath::RoundToInt(Look.Get(Key, -1.0f));
			return Index >= 0 && Index < Choices ? Index : -1;
		};
		const auto SeedOf = [&Presets, &Theirs](int32 Index) { return Theirs.empty() ? Presets[Index].seed : Theirs[Index].seed; };
		const int32 First = Picked(CreatorPeople::FacePresetKey);
		const int32 Second = Picked(CreatorPeople::FacePreset2Key);
		if (First < 0 && Look.Seed < 0 && !Look.Values.Contains(CreatorPeople::FaceNumberKey))
		{
			return colony::RealFaceWeights{};  // the creator's untouched base person
		}
		const uint32 OwnNumber = static_cast<uint32>(FMath::Max(0.0f, Look.Get(CreatorPeople::FaceNumberKey, static_cast<float>(CreatorFaceSeed(Look.Seed)))));
		const colony::RealFaceWeights A = colony::realFace(Rules, First >= 0 ? SeedOf(First) : OwnNumber);
		const colony::RealFaceWeights B = Second >= 0 ? colony::realFace(Rules, SeedOf(Second)) : A;
		const float Blend = Second >= 0 ? FMath::Clamp(Look.Get(CreatorPeople::FaceBlendKey, 0.5f), 0.0f, 1.0f) : 0.0f;
		const float Strength = Look.Get(CreatorPeople::FaceStrengthKey, 1.0f);
		const colony::RaceFace& Race = LifelikePeople::Race(P.Race);
		P.RaceFace = colony::raceBlendFace(Race, Look.bFemale, First, Second, Blend, Strength);
		if (First < 0)
		{
			const colony::RaceFaceWeights Own = colony::raceOwnFace(Race, Look.bFemale, OwnNumber);
			for (size_t i = 0; i < Own.size(); ++i)
			{
				P.RaceFace[i] += Own[i] * (1.0f - Blend) * FMath::Clamp(Strength, 0.0f, 1.5f);
			}
		}
		if (Race.fiendish > 0 && Look.Values.Contains(CreatorPeople::FiendishKey))
		{
			P.RaceFace = colony::raceFiend(Race, Look.bFemale, P.RaceFace, OwnNumber, Look.Get(CreatorPeople::FiendishKey, 0.0f));
		}
		return colony::blendFaces(A, B, Blend, Strength);
	}

	FCreatorPerson CreatorLookPerson(const CreatorPeople::FLook& Look)
	{
		FCreatorPerson P = CreatorPeopleMake(Look.Seed, Look.bFemale);
		if (Look.Seed >= 0 && Look.Get(TEXT("builds"), 0.0f) > 0.5f)
		{
			CreatorRollBuild(P, Look.Seed);
		}
		float RolledMean[CreatorFaceShapeCount];
		CreatorShapeMean(P, RolledMean);  // what their face was rolled round
		// Their race, before anything the look itself says: what the player set goes over it.
		CreatorWearRace(P, FMath::RoundToInt(Look.Get(TEXT("race"), 0.0f)), Look.Seed);
		if (Look.Get(TEXT("cat"), 0.0f) > 0.5f)
		{
			P.Kind = ECreatorKind::Beast;
		}
		for (const FCreatorBuildSlider& Slider : CreatorBuildSliders)
		{
			P.*Slider.Value = FMath::Clamp(Look.Get(Slider.Key, P.*Slider.Value), -1.0f, 1.0f);
		}
		P.Height = Look.Get(TEXT("height"), P.Height);
		P.Sex = Look.Get(TEXT("sex"), P.Sex);
		P.Older = Look.Get(TEXT("older"), P.Older);
		P.Weight = Look.Get(TEXT("weight"), P.Weight);
		P.Muscle = Look.Get(TEXT("muscle"), P.Muscle);
		P.FatNow = Look.Get(TEXT("fatNow"), 0.0f);
		P.MuscleNow = Look.Get(TEXT("muscleNow"), 0.0f);
		P.Breasts = P.bFemale ? Look.Get(TEXT("breasts"), P.Breasts) : 0.0f;
		P.Ethnicity = FMath::RoundToInt(Look.Get(TEXT("ethnicity"), static_cast<float>(P.Ethnicity)));
		if (IsLifelikeOn() && Look.Seed >= 0)
		{
			CreatorSoftenFace(P, RolledMean, CreatorFaceSeed(Look.Seed));
		}
		P.RealFace = CreatorLookFace(P, Look);
		for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
		{
			P.FaceShape[f] = FMath::Clamp(Look.Get(CreatorFaceShapes[f].Key, P.FaceShape[f]), -1.0f, 1.0f);
		}
		P.LegLength = FMath::Clamp(Look.Get(TEXT("legLength"), P.LegLength), 0.9f, 1.15f);
		P.ArmLength = FMath::Clamp(Look.Get(TEXT("armLength"), P.ArmLength), 0.9f, 1.12f);
		const int32 Animal = FMath::Clamp(FMath::RoundToInt(Look.Get(TEXT("kin"), 0.0f)), 0, KinCount - 1);
		P.Kin = Animal > 0 ? KinRandomLook(Animal, Look.Seed) : FKinLook();  // the coat this person would have, unless the look says otherwise
		if (Animal > 0)
		{
			for (const FKinSlider& Slider : KinSliders)
			{
				P.Kin.*Slider.Value = FMath::Clamp(Look.Get(Slider.Key, P.Kin.*Slider.Value), Slider.Min, Slider.Max);
			}
			for (const FKinColour& Colour : KinColours)
			{
				FLinearColor& Value = P.Kin.*Colour.Value;
				const FString Key(Colour.Key);
				Value = FLinearColor(Look.Get(*(Key + TEXT("R")), Value.R), Look.Get(*(Key + TEXT("G")), Value.G), Look.Get(*(Key + TEXT("B")), Value.B));
			}
			P.HairStyle = 0;  // the coat is its hair, unless the look picks a style (below)
		}
		// Wings: a harpy's with her legs and ears when nothing else is said; a bird's or leather ones on a person's own feet, on men too.
		const bool bLeather = Look.Get(HarpyLeatherKey, 0.0f) > 0.5f;
		const bool bBirdLegs = Look.Get(HarpyLegsKey, bLeather ? 0.0f : 1.0f) > 0.5f;
		P.Hair[0] = Look.Get(TEXT("hairR"), P.Hair[0]);  // before the wings: feathers go by it
		P.Hair[1] = Look.Get(TEXT("hairG"), P.Hair[1]);
		P.Hair[2] = Look.Get(TEXT("hairB"), P.Hair[2]);
		const FLinearColor Natural(P.Hair[0], P.Hair[1], P.Hair[2]);
		P.Harpy = bLeather ? LeatherWingsFor(CreatorWingSkin(P, &Look), Look.Seed) : (bBirdLegs ? HarpyRandomLook(Look.Seed, Natural) : ButeosRandomLook(Look.Seed, Natural));
		P.Harpy.bLeather = bLeather;
		P.Harpy.bBirdLegs = bBirdLegs;
		P.Harpy.bOn = (P.bFemale || !bBirdLegs) && Look.Get(TEXT("harpy"), 0.0f) > 0.5f;
		for (const FHarpySlider& Slider : HarpySliders)
		{
			P.Harpy.*Slider.Value = FMath::Clamp(Look.Get(Slider.Key, P.Harpy.*Slider.Value), Slider.Min, Slider.Max);
		}
		for (const FHarpyColour& Colour : HarpyColours)
		{
			FLinearColor& Value = P.Harpy.*Colour.Value;
			const FString Key(Colour.Key);
			Value = FLinearColor(Look.Get(*(Key + TEXT("R")), Value.R), Look.Get(*(Key + TEXT("G")), Value.G), Look.Get(*(Key + TEXT("B")), Value.B));
		}
		P.EthAfrican = FMath::Clamp(Look.Get(TEXT("ethAfrican"), P.EthAfrican), 0.0f, 1.0f);
		P.EthAsian = FMath::Clamp(Look.Get(TEXT("ethAsian"), P.EthAsian), 0.0f, 1.0f);
		P.HairStyle = FMath::RoundToInt(Look.Get(TEXT("hairStyle"), static_cast<float>(P.HairStyle)));
		P.HairOmbre = FMath::Clamp(Look.Get(TEXT("hairOmbre"), P.HairOmbre), 0.0f, 1.0f);
		P.HairStreaks = FMath::Clamp(Look.Get(TEXT("hairStreaks"), P.HairStreaks), 0.0f, 1.0f);
		P.bHairDyed = Look.Get(TEXT("dye"), 0.0f) > 0.5f;
		P.HairDye[0] = Look.Get(TEXT("dyeR"), P.HairDye[0]);
		P.HairDye[1] = Look.Get(TEXT("dyeG"), P.HairDye[1]);
		P.HairDye[2] = Look.Get(TEXT("dyeB"), P.HairDye[2]);
		CreatorSetSkin(P, Look.Get(TEXT("skinR"), P.Skin[0]), Look.Get(TEXT("skinG"), P.Skin[1]), Look.Get(TEXT("skinB"), P.Skin[2]));
		if (Look.Values.Contains(TEXT("irisR")))
		{
			P.bOwnIris = P.bPickedIris = true;
			P.IrisStrength = 0.85f;
			P.Iris[0] = Look.Get(TEXT("irisR"), P.Iris[0]);
			P.Iris[1] = Look.Get(TEXT("irisG"), P.Iris[1]);
			P.Iris[2] = Look.Get(TEXT("irisB"), P.Iris[2]);
		}
		P.bMhEyes = Look.Get(TEXT("mhEyes"), 0.0f) > 0.5f;
		P.bMhFace = Look.Get(TEXT("mhFace"), 0.0f) > 0.5f;
		// On unless unticked (sneed 2026-12-10: "i like the metahuman shapes expressions these are now on by default and
		// used for all pawns spawned from now on keep old stuff"): a look without the key (every new person, random or
		// made) gets MetaHuman's face shapes; an explicit 0 keeps the old faceunits shapes.
		P.bMhShapes = Look.Get(TEXT("mhShapes"), 1.0f) > 0.5f;
		// Off unless ticked (sneed 2026-12-14: the face shapes above stay the default; this one is to compare).
		P.bMhRig = Look.Get(TEXT("mhRig"), 0.0f) > 0.5f;
		// Off unless ticked (sneed 2026-12-16: "an option to use our current body and then a new one metahuman mesh body so i
		// can tick and compare").
		P.bMhMesh = Look.Get(TEXT("mhMesh"), 0.0f) > 0.5f;
		switch (FMath::RoundToInt(Look.Get(TEXT("pubic"), 0.0f)))  // none unless picked (sneed 2026-11-26: "default the pubic hair as off")
		{
		case 0: P.Pubic = 0; break;
		case 2: P.Pubic = 1; P.PubicLength = 0.45f; P.PubicCoverage = 0.6f; break;
		case 3: P.Pubic = 1; P.bShaved = true; break;
		default: P.Pubic = 1; break;
		}
		// The rest of the old creator's choices (sneed 2026-11-25: "genital size, tattoos, jewellery ... that we had in the
		// old character creator"): only what the player picks, never generated.
		P.Genital = FMath::Clamp(Look.Get(TEXT("genital"), P.Genital), -1.0f, 1.0f);
		P.Innie = FMath::Clamp(Look.Get(TEXT("innie"), P.Innie), 0.0f, 1.0f);
		P.LabiaThick = FMath::Clamp(Look.Get(TEXT("labiaThick"), P.LabiaThick), 0.0f, 1.0f);
		P.Pigment = FMath::Clamp(Look.Get(TEXT("pigment"), P.Pigment), 0.0f, 1.0f);
		P.ChinShadow = FMath::Clamp(Look.Get(TEXT("chinShadow"), P.ChinShadow), 0.0f, 1.0f);
		P.Freckles = FMath::Clamp(Look.Get(TEXT("freckles"), P.Freckles), 0.0f, 1.0f);
		P.Moles = FMath::Clamp(Look.Get(TEXT("moles"), P.Moles), 0.0f, 1.0f);
		P.Veins = FMath::Clamp(Look.Get(TEXT("veins"), P.Veins), 0.0f, 1.0f);
		P.BodyHair = FMath::Clamp(Look.Get(TEXT("bodyHair"), CreatorBodyHair(P)), 0.0f, 1.0f);
		P.Flush = FMath::Clamp(Look.Get(TEXT("rosy"), P.Flush), 0.0f, 1.0f);
		P.Makeup = FMath::Clamp(FMath::RoundToInt(Look.Get(CreatorPeople::MakeupKey, static_cast<float>(P.Makeup))), 0, FMath::Max(0, CreatorPeople::MakeupLabels().Num() - 1));
		P.RaceFeatures = FMath::Clamp(Look.Get(CreatorPeople::RaceFeaturesKey, P.RaceFeatures), 0.3f, 1.2f);
		P.MakeupAmount = FMath::Clamp(Look.Get(CreatorPeople::MakeupAmountKey, P.MakeupAmount), 0.0f, 1.5f);
		P.Brows.shape = FMath::Clamp(FMath::RoundToInt(Look.Get(CreatorPeople::BrowShapeKey, static_cast<float>(P.Brows.shape))), 0, FMath::Max(0, CreatorPeople::BrowShapeLabels().Num() - 1));
		P.Brows.thickness = FMath::Clamp(Look.Get(CreatorPeople::BrowThicknessKey, P.Brows.thickness), colony::kLeastBrow, colony::kMostBrow);
		P.Brows.fullness = FMath::Clamp(Look.Get(CreatorPeople::BrowFullnessKey, P.Brows.fullness), 0.3f, 1.5f);
		P.Brows.arch = FMath::Clamp(Look.Get(CreatorPeople::BrowArchKey, P.Brows.arch), -1.0f, 1.0f);
		P.bOwnBrowColour = Look.Values.Contains(TEXT("browR"));
		if (P.bOwnBrowColour)
		{
			P.BrowColour[0] = Look.Get(TEXT("browR"), P.BrowColour[0]);
			P.BrowColour[1] = Look.Get(TEXT("browG"), P.BrowColour[1]);
			P.BrowColour[2] = Look.Get(TEXT("browB"), P.BrowColour[2]);
		}
		P.LipGloss = FMath::Min(Look.Get(CreatorPeople::LipGlossKey, P.LipGloss), 1.0f);
		P.SkinScan = FMath::Clamp(FMath::RoundToInt(Look.Get(CreatorPeople::SkinScanKey, static_cast<float>(P.SkinScan))), 0, FMath::Max(0, CreatorPeople::SkinScanLabels(P.bFemale).Num() - 1));
		P.Stubble = P.bFemale ? 0.0f : FMath::Clamp(Look.Get(TEXT("stubble"), P.Stubble), 0.0f, 1.0f);
		for (int32 j = 0; j < CreatorJewelCount; ++j)
		{
			const int32 Worn = FMath::RoundToInt(Look.Get(*FString::Printf(TEXT("jewel%d"), j), 0.0f));  // metal + 1, 0 none
			P.Jewels[j] = Worn > 0;
			P.Metal[j] = FMath::Clamp(Worn - 1, 0, static_cast<int32>(UE_ARRAY_COUNT(CreatorMetalNames)) - 1);
		}
		TArray<FString> AreaNames;
		CreatorAreas(P.Looks.MakeHuman).GetKeys(AreaNames);
		AreaNames.Sort();
		for (int32 m = 0; m < 4; ++m)
		{
			FCreatorMark& Mark = P.Marks[m];
			const auto Value = [&Look, m](const TCHAR* Field, float Default)
			{
				return Look.Get(*FString::Printf(TEXT("mark%d%s"), m, Field), Default);
			};
			const int32 Design = FMath::RoundToInt(Value(TEXT("Design"), -1.0f));
			const int32 AreaIndex = FMath::RoundToInt(Value(TEXT("Area"), 0.0f));
			Mark.bOn = Design >= 0 && Design < 16 && AreaNames.IsValidIndex(AreaIndex);
			if (!Mark.bOn)
			{
				continue;
			}
			Mark.Design = Design;
			Mark.Area = AreaNames[AreaIndex];
			Mark.Size = FMath::Clamp(Value(TEXT("Size"), Mark.Size), 3.0f, 40.0f);
			Mark.Angle = Value(TEXT("Angle"), Mark.Angle);
			Mark.Opacity = FMath::Clamp(Value(TEXT("Opacity"), Mark.Opacity), 0.0f, 1.0f);
			Mark.Colour[0] = Value(TEXT("R"), Mark.Colour[0]);
			Mark.Colour[1] = Value(TEXT("G"), Mark.Colour[1]);
			Mark.Colour[2] = Value(TEXT("B"), Mark.Colour[2]);
		}
		P.bBlink = false;
		return P;
	}
}

int32 CreatorPeople::JewelCount()
{
	return CreatorJewelCount;
}

FString CreatorPeople::JewelLabel(int32 Index)
{
	return Index >= 0 && Index < CreatorJewelCount ? FString(UTF8_TO_TCHAR(CreatorJewels[Index].Label)) : FString();
}

int32 CreatorPeople::MetalCount()
{
	return UE_ARRAY_COUNT(CreatorMetalNames);
}

FString CreatorPeople::MetalLabel(int32 Index)
{
	return Index >= 0 && Index < MetalCount() ? FString(UTF8_TO_TCHAR(CreatorMetalNames[Index])) : FString();
}

int32 CreatorPeople::MarkDesignCount()
{
	return UE_ARRAY_COUNT(CreatorMarkNames);
}

FString CreatorPeople::MarkDesignLabel(int32 Index)
{
	return Index >= 0 && Index < MarkDesignCount() ? FString(UTF8_TO_TCHAR(CreatorMarkNames[Index])) : FString();
}

bool CreatorPeople::MarkDesignTakesColour(int32 Index)
{
	const int32 Kind = CreatorMarkKind(Index);
	return Kind == 0 || Kind == 3;  // tattoo ink and paint; scars and brands are the skin's own
}

TArray<FString> CreatorPeople::MarkAreas(const FLook& Look)
{
	const FCreatorPerson P = CreatorPeopleMake(Look.Seed, Look.bFemale);
	TArray<FString> AreaNames;
	CreatorAreas(P.Looks.MakeHuman).GetKeys(AreaNames);
	AreaNames.Sort();
	return AreaNames;
}

FString CreatorPeople::Encode(const FLook& Look)
{
	FString Text = FString::Printf(TEXT("seed=%d;female=%d;"), Look.Seed, Look.bFemale ? 1 : 0);
	TArray<FString> Keys;
	Look.Values.GetKeys(Keys);
	Keys.Sort();
	for (const FString& Key : Keys)
	{
		Text += FString::Printf(TEXT("%s=%.4g;"), *Key, Look.Values[Key]);
	}
	return Text;
}

bool CreatorPeople::Decode(const FString& Text, FLook& Out)
{
	Out = FLook();
	bool bSeed = false;
	TArray<FString> Parts;
	Text.ParseIntoArray(Parts, TEXT(";"), true);
	for (const FString& Part : Parts)
	{
		FString Key;
		FString Value;
		if (!Part.Split(TEXT("="), &Key, &Value))
		{
			continue;
		}
		if (Key == TEXT("seed"))
		{
			Out.Seed = FCString::Atoi(*Value);
			bSeed = true;
		}
		else if (Key == TEXT("female"))
		{
			Out.bFemale = FCString::Atoi(*Value) != 0;
		}
		else if (!Key.IsEmpty())
		{
			Out.Values.Add(Key, FCString::Atof(*Value));
		}
	}
	return bSeed;
}

CreatorPeople::FLook CreatorPeople::Expanded(const FLook& Look)
{
	const FCreatorPerson P = CreatorLookPerson(Look);
	FLook Out = Look;
	const auto Keep = [&Out](const TCHAR* Name, float Value)
	{
		if (!Out.Values.Contains(Name))
		{
			Out.Values.Add(Name, Value);
		}
	};
	Keep(TEXT("height"), P.Height);
	Keep(TEXT("sex"), P.Sex);
	Keep(TEXT("older"), P.Older);
	Keep(TEXT("weight"), P.Weight);
	Keep(TEXT("muscle"), P.Muscle);
	for (const FCreatorBuildSlider& Slider : CreatorBuildSliders)
	{
		Keep(Slider.Key, P.*Slider.Value);
	}
	Keep(TEXT("breasts"), P.Breasts);
	for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
	{
		Keep(CreatorFaceShapes[f].Key, P.FaceShape[f]);
	}
	Keep(TEXT("legLength"), P.LegLength);
	Keep(TEXT("armLength"), P.ArmLength);
	Keep(TEXT("harpy"), P.Harpy.bOn ? 1.0f : 0.0f);
	Keep(HarpyLegsKey, P.Harpy.bBirdLegs ? 1.0f : 0.0f);
	Keep(HarpyLeatherKey, P.Harpy.bLeather ? 1.0f : 0.0f);
	for (const FHarpySlider& Slider : HarpySliders)
	{
		Keep(Slider.Key, P.Harpy.*Slider.Value);
	}
	for (const FHarpyColour& Colour : HarpyColours)
	{
		const FString Key(Colour.Key);
		const FLinearColor& Value = P.Harpy.*Colour.Value;
		Keep(*(Key + TEXT("R")), Value.R);
		Keep(*(Key + TEXT("G")), Value.G);
		Keep(*(Key + TEXT("B")), Value.B);
	}
	Keep(TEXT("kin"), static_cast<float>(P.Kin.Kin));
	Keep(TEXT("race"), 0.0f);
	Keep(TEXT("cat"), 0.0f);
	for (const FKinSlider& Slider : KinSliders)
	{
		Keep(Slider.Key, P.Kin.*Slider.Value);
	}
	for (const FKinColour& Colour : KinColours)
	{
		const FString Key(Colour.Key);
		const FLinearColor& Value = P.Kin.*Colour.Value;
		Keep(*(Key + TEXT("R")), Value.R);
		Keep(*(Key + TEXT("G")), Value.G);
		Keep(*(Key + TEXT("B")), Value.B);
	}
	Keep(TEXT("ethnicity"), static_cast<float>(P.Ethnicity));
	Keep(FacePresetKey, -1.0f);
	Keep(FacePreset2Key, -1.0f);
	Keep(FaceBlendKey, 0.5f);
	Keep(FaceStrengthKey, 1.0f);
	Keep(TEXT("ethAfrican"), P.EthAfrican);
	Keep(TEXT("ethAsian"), P.EthAsian);
	if (P.bOwnIris)
	{
		Keep(TEXT("irisR"), P.Iris[0]);
		Keep(TEXT("irisG"), P.Iris[1]);
		Keep(TEXT("irisB"), P.Iris[2]);
	}
	Keep(TEXT("hairStyle"), static_cast<float>(P.HairStyle));
	Keep(TEXT("hairR"), P.Hair[0]);
	Keep(TEXT("hairG"), P.Hair[1]);
	Keep(TEXT("hairB"), P.Hair[2]);
	Keep(TEXT("hairOmbre"), P.HairOmbre);
	Keep(TEXT("hairStreaks"), P.HairStreaks);
	Keep(TEXT("dye"), P.bHairDyed ? 1.0f : 0.0f);
	Keep(TEXT("skinR"), P.Skin[0]);
	Keep(TEXT("skinG"), P.Skin[1]);
	Keep(TEXT("skinB"), P.Skin[2]);
	Keep(TEXT("pubic"), 0.0f);
	Keep(TEXT("genital"), P.Genital);
	Keep(TEXT("innie"), P.Innie);
	Keep(TEXT("labiaThick"), P.LabiaThick);
	Keep(TEXT("pigment"), P.Pigment);
	Keep(TEXT("chinShadow"), P.ChinShadow);
	Keep(TEXT("freckles"), P.Freckles);
	Keep(TEXT("moles"), P.Moles);
	Keep(TEXT("veins"), P.Veins);
	Keep(TEXT("bodyHair"), P.BodyHair);
	Keep(TEXT("rosy"), P.Flush);
	Keep(TEXT("stubble"), P.Stubble);
	Keep(CreatorPeople::MakeupKey, static_cast<float>(P.Makeup));
	Keep(CreatorPeople::RaceFeaturesKey, P.RaceFeatures);
	if (RaceHasFiends(P.Race))
	{
		const colony::RaceFace& Theirs = LifelikePeople::Race(P.Race);
		const int32 Count = FMath::Min(static_cast<int32>(Theirs.presets[P.bFemale ? 0 : 1].size()), colony::kRaceFaces);
		float Fiend = 0.0f;
		float All = 0.0f;
		for (int32 Face = 0; Face < Count; ++Face)
		{
			All += P.RaceFace[Face];
			Fiend += Face >= Count - Theirs.fiendish ? P.RaceFace[Face] : 0.0f;
		}
		Keep(CreatorPeople::FiendishKey, All > 0.0f ? Fiend / All : 0.0f);
	}
	Keep(CreatorPeople::MakeupAmountKey, P.MakeupAmount);
	Keep(CreatorPeople::LipGlossKey, CreatorMakeup(P).gloss);
	Keep(CreatorPeople::BrowShapeKey, static_cast<float>(P.Brows.shape));
	Keep(CreatorPeople::BrowThicknessKey, P.Brows.thickness);
	Keep(CreatorPeople::BrowFullnessKey, P.Brows.fullness);
	Keep(CreatorPeople::BrowArchKey, P.Brows.arch);
	Keep(CreatorPeople::SkinScanKey, static_cast<float>(P.SkinScan));
	return Out;
}

FSimPawnLooks CreatorPeople::LooksFor(const FLook& Look, const FSimPawnLooks& From)
{
	const FCreatorPerson P = CreatorLookPerson(Look);
	FSimPawnLooks Looks = From;
	Looks.bFemale = Look.bFemale;
	Looks.MakeHuman = P.Looks.MakeHuman;
	Looks.Height = 1.0f;  // the MakeHuman mesh carries the height (CreatorApply)
	// As CreatorApply sets them: the creator's colours are as seen (sRGB), the looks' are linear.
	Looks.Skin = FLinearColor::FromSRGBColor(FLinearColor(P.Skin[0], P.Skin[1], P.Skin[2]).ToFColor(false));
	Looks.Hair = FLinearColor::FromSRGBColor(FLinearColor(P.Hair[0], P.Hair[1], P.Hair[2]).ToFColor(false));
	return Looks;
}

bool CreatorPeople::Apply(const FLook& Look, ASimPawnActor& Pawn)
{
	const FCreatorPerson P = CreatorLookPerson(Look);
	if (!Pawn.GetMakeHumanMesh() || Pawn.GetLooks().MakeHuman != P.Looks.MakeHuman)
	{
		return false;
	}
	CreatorApply(P, Pawn, CreatorPeopleWant4K());
	return true;
}

namespace
{
	// The made expressions in the viewer: all but the first ("Neutral", a still face). The captured emotions are not in
	// it (sneed 2026-12-03: "remove the (captured by actor) varieties of emotions they talk"); pawns still show them by
	// mood in play (docs/design/faces-mocap.md).
	constexpr int32 CreatorViewerMade = static_cast<int32>(UE_ARRAY_COUNT(CreatorExpressions)) - 1;
	// Before them when "MetaHuman expressions" is ticked: MetaHuman's own emotion loops (assets/face_mocap/mh_clips.json), the ones it has.
	struct FCreatorMhEmotion
	{
		const TCHAR* Label;
		const TCHAR* Emotion;
	};
	const FCreatorMhEmotion CreatorMhEmotions[] = {{TEXT("Calm (MetaHuman)"), TEXT("mh_neutral")}, {TEXT("Angry (MetaHuman)"), TEXT("mh_anger")},
		{TEXT("Afraid (MetaHuman)"), TEXT("mh_fear")}, {TEXT("Happy (MetaHuman)"), TEXT("mh_happiness")}, {TEXT("Sad (MetaHuman)"), TEXT("mh_sadness")},
		{TEXT("Surprised (MetaHuman)"), TEXT("mh_surprise")},
		// Held poses from MetaHuman's own peak poses and face range-of-motion take (sneed 2026-12-10: "got more emotions from
		// metahuman you can add?"; tools/makehuman/mh_expressions.py HELD).
		{TEXT("Furious (MetaHuman)"), TEXT("mh_fury")}, {TEXT("Terrified (MetaHuman)"), TEXT("mh_terror")},
		{TEXT("Joyful (MetaHuman)"), TEXT("mh_joy")}, {TEXT("Grieving (MetaHuman)"), TEXT("mh_grief")},
		{TEXT("Astonished (MetaHuman)"), TEXT("mh_astonished")}, {TEXT("Laughing (MetaHuman)"), TEXT("mh_laugh")},
		{TEXT("Smiling (MetaHuman)"), TEXT("mh_smile")}, {TEXT("Smirking (MetaHuman)"), TEXT("mh_smirk")},
		{TEXT("Kiss (MetaHuman)"), TEXT("mh_kiss")}, {TEXT("Scowling (MetaHuman)"), TEXT("mh_scowl")},
		{TEXT("Disgusted (MetaHuman)"), TEXT("mh_disgust")}, {TEXT("Sceptical (MetaHuman)"), TEXT("mh_sceptical")},
		{TEXT("Wincing (MetaHuman)"), TEXT("mh_wince")}};
	TArray<int32> CreatorMhViewerList()
	{
		TArray<int32> Out;
		const FPawnFaceMocapLibrary& Library = FPawnFaceMocapLibrary::Get();
		for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(CreatorMhEmotions)); ++i)
		{
			const TArray<int32>* Takes = Library.ByEmotion.Find(FName(CreatorMhEmotions[i].Emotion));
			if (Takes && !Takes->IsEmpty())
			{
				Out.Add(i);
			}
		}
		return Out;
	}

	/** A viewer index as a made expression (OutMade: CreatorExpressions minus Neutral) or a MetaHuman loop (OutMh: into
	 *  CreatorMhEmotions); the other is INDEX_NONE. MetaHuman's loops come first when listed. False past the end. */
	bool CreatorViewerEntry(int32 Index, bool bMetaHuman, int32& OutMade, int32& OutMh)
	{
		OutMade = INDEX_NONE;
		OutMh = INDEX_NONE;
		if (Index < 0)
		{
			return false;
		}
		const TArray<int32> Mh = bMetaHuman ? CreatorMhViewerList() : TArray<int32>();
		if (Index < Mh.Num())
		{
			OutMh = Mh[Index];
			return true;
		}
		const int32 Made = Index - Mh.Num();
		if (Made < CreatorViewerMade)
		{
			OutMade = Made;
			return true;
		}
		return false;
	}
}

int32 CreatorPeople::ExpressionCount(bool bMetaHuman)
{
	return CreatorViewerMade + (bMetaHuman ? CreatorMhViewerList().Num() : 0);
}

FString CreatorPeople::ExpressionLabel(int32 Index, bool bMetaHuman)
{
	int32 Made = INDEX_NONE;
	int32 Mh = INDEX_NONE;
	if (!CreatorViewerEntry(Index, bMetaHuman, Made, Mh))
	{
		return FString();
	}
	return Mh != INDEX_NONE ? FString(CreatorMhEmotions[Mh].Label) : FString(UTF8_TO_TCHAR(CreatorExpressions[Made + 1].Name));
}

void CreatorPeople::ShowExpression(int32 Index, ASimPawnActor& Pawn, bool bMetaHuman)
{
	int32 Made = INDEX_NONE;
	int32 Mh = INDEX_NONE;
	if (!CreatorViewerEntry(Index, bMetaHuman, Made, Mh))
	{
		Pawn.StopFacePreview();
		return;
	}
	if (Mh != INDEX_NONE)
	{
		Pawn.ShowFacePreviewCaptured(FName(CreatorMhEmotions[Mh].Emotion));
		return;
	}
	TArray<TPair<FName, float>> Units;
	// A body with ARKit's face shapes shows the expression's ARKit version on them (PawnExpressions.h), an older one
	// MakeHuman's units.
	const TArrayView<const FPawnArkitWeight> Arkit = PawnArkitExpression(CreatorExpressions[Made + 1].Name);
	if (Pawn.HasArkitFace() && !Arkit.IsEmpty())
	{
		for (const FPawnArkitWeight& Curve : Arkit)
		{
			Units.Emplace(FPawnFaceMocapLibrary::DirectMorph(Curve.Curve), Curve.Weight * FPawnFaceMocapLibrary::Get().GainOf(Curve.Curve));
		}
	}
	else
	{
		for (const TPair<int32, float>& Unit : CreatorExpressions[Made + 1].Units)
		{
			Units.Emplace(FName(*(FString(TEXT("Face_")) + CreatorUnits[Unit.Key])), Unit.Value);
		}
	}
	Pawn.ShowFacePreview(Units);
}

int32 CreatorPeople::FaceShapeCount()
{
	return CreatorFaceShapeCount;
}

FString CreatorPeople::FaceShapeLabel(int32 Index)
{
	return Index >= 0 && Index < CreatorFaceShapeCount ? FString(UTF8_TO_TCHAR(CreatorFaceShapes[Index].Label)) : FString();
}

FString CreatorPeople::FaceShapeKey(int32 Index)
{
	return Index >= 0 && Index < CreatorFaceShapeCount ? FString(CreatorFaceShapes[Index].Key) : FString();
}

namespace
{
	/** The look's own face again: no hand-set face sliders, no presets. */
	void CreatorForgetFace(CreatorPeople::FLook& Look)
	{
		for (const FCreatorFaceShape& Shape : CreatorFaceShapes)
		{
			if (!Shape.bBody)
			{
				Look.Values.Remove(Shape.Key);
			}
		}
		for (const TCHAR* Key : {CreatorPeople::FacePresetKey, CreatorPeople::FacePreset2Key, CreatorPeople::FaceBlendKey, CreatorPeople::FaceStrengthKey, CreatorPeople::FiendishKey})
		{
			Look.Values.Remove(Key);
		}
	}
}

TArray<FString> CreatorPeople::MakeupLabels()
{
	TArray<FString> Names;
	for (const colony::FaceMakeupLook& Worn : LifelikePeople::Looks().looks)
	{
		Names.Add(UTF8_TO_TCHAR(Worn.name.c_str()));
	}
	return Names;
}

TArray<FString> CreatorPeople::BrowShapeLabels()
{
	TArray<FString> Names;
	for (const colony::BrowShape& Shape : LifelikePeople::BrowShapes().shapes)
	{
		Names.Add(UTF8_TO_TCHAR(Shape.name.c_str()));
	}
	return Names;
}

TArray<FString> CreatorPeople::SkinScanLabels(bool bFemale)
{
	TArray<FString> Names;
	for (const colony::ScannedSkin& Skin : LifelikePeople::Looks().skins[bFemale ? 0 : 1])
	{
		Names.Add(UTF8_TO_TCHAR(Skin.name.c_str()));
	}
	return Names;
}

int32 CreatorPeople::FacePresetCount(bool bFemale, int32 Race)
{
	const std::vector<colony::RaceFacePreset>& Theirs = LifelikePeople::Race(Race).presets[bFemale ? 0 : 1];
	return static_cast<int32>(Theirs.empty() ? LifelikePeople::Faces().presets[bFemale ? 0 : 1].size() : Theirs.size());
}

FString CreatorPeople::FacePresetLabel(bool bFemale, int32 Race, int32 Index)
{
	if (Index < 0 || Index >= FacePresetCount(bFemale, Race))
	{
		return FString();
	}
	const std::vector<colony::RaceFacePreset>& Theirs = LifelikePeople::Race(Race).presets[bFemale ? 0 : 1];
	return UTF8_TO_TCHAR((Theirs.empty() ? LifelikePeople::Faces().presets[bFemale ? 0 : 1][Index].name : Theirs[Index].name).c_str());
}

void CreatorPeople::RandomFace(FLook& Look)
{
	FCreatorPerson P = CreatorLookPerson(Look);
	if (P.Kin.Kin > 0)  // an animal's head has sliders of its own
	{
		KinRollFace(P.Kin, FMath::RandRange(1, 0x7ffffff));
		for (const FKinSlider& Slider : KinSliders)
		{
			if (Slider.Shape)
			{
				Look.Values.Add(Slider.Key, P.Kin.*Slider.Value);
			}
		}
		return;
	}
	if (IsLifelikeOn())
	{
		// Another real face, and the sliders back to a hint: a hand-set one would sit on somebody else's bones.
		CreatorForgetFace(Look);
		Look.Values.Add(FaceNumberKey, static_cast<float>(FMath::RandRange(1, 9999)));
		return;
	}
	CreatorRandomFace(P, []() { return FMath::FRand(); }, true, false);
	for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
	{
		if (!CreatorFaceShapes[f].bBody)
		{
			Look.Values.Add(CreatorFaceShapes[f].Key, P.FaceShape[f]);
		}
	}
}

void CreatorPeople::RandomBuild(FLook& Look)
{
	FCreatorPerson P = CreatorLookPerson(Look);
	CreatorRandomFace(P, []() { return FMath::FRand(); }, false, true);
	// Fat, muscle and frame too, the rare builds included.
	FRandomStream R(FMath::RandRange(1, 0x7ffffff));
	const auto Spread = [&R]() { return (R.FRand() + R.FRand() + R.FRand() - 1.5f) * 2.0f; };
	P.Weight = FMath::Clamp((P.bFemale ? -0.15f : 0.0f) + 0.32f * Spread(), -0.8f, 0.9f);
	P.Muscle = FMath::Clamp(0.3f * Spread(), -0.7f, 0.8f);
	CreatorRollBuild(P, R.GetCurrentSeed());
	Look.Values.Add(TEXT("weight"), P.Weight);
	Look.Values.Add(TEXT("muscle"), P.Muscle);
	for (const FCreatorBuildSlider& Slider : CreatorBuildSliders)
	{
		Look.Values.Add(Slider.Key, P.*Slider.Value);
	}
	for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
	{
		if (CreatorFaceShapes[f].bBody)
		{
			Look.Values.Add(CreatorFaceShapes[f].Key, P.FaceShape[f]);
		}
	}
}

bool CreatorPeople::FaceShapeIsBody(int32 Index)
{
	return Index >= 0 && Index < CreatorFaceShapeCount && CreatorFaceShapes[Index].bBody;
}

int32 CreatorPeople::EthnicityCount()
{
	return CreatorEthnicities().Num();
}

FString CreatorPeople::EthnicityLabel(int32 Index)
{
	if (Index == CreatorEthnicityMixed())
	{
		return TEXT("Mixed");
	}
	return CreatorEthnicities().IsValidIndex(Index) ? FString(UTF8_TO_TCHAR(CreatorEthnicities()[Index].Name)) : FString();
}

int32 CreatorPeople::EthnicityOf(const FLook& Look)
{
	return CreatorLookPerson(Look).Ethnicity;
}

void CreatorPeople::ApplyEthnicity(FLook& Look, int32 Index)
{
	FCreatorPerson P = CreatorLookPerson(Look);
	CreatorSetEthnicity(P, Index, []() { return FMath::FRand(); }, false);
	Look.Values.Add(TEXT("ethnicity"), static_cast<float>(P.Ethnicity));
	Look.Values.Add(TEXT("ethAfrican"), P.EthAfrican);
	Look.Values.Add(TEXT("ethAsian"), P.EthAsian);
	Look.Values.Add(TEXT("skinR"), P.Skin[0]);
	Look.Values.Add(TEXT("skinG"), P.Skin[1]);
	Look.Values.Add(TEXT("skinB"), P.Skin[2]);
	Look.Values.Remove(TEXT("skinTone"));  // the skin slider finds the new colour's place
	Look.Values.Add(TEXT("hairR"), P.Hair[0]);
	Look.Values.Add(TEXT("hairG"), P.Hair[1]);
	Look.Values.Add(TEXT("hairB"), P.Hair[2]);
	Look.Values.Add(TEXT("irisR"), P.Iris[0]);
	Look.Values.Add(TEXT("irisG"), P.Iris[1]);
	Look.Values.Add(TEXT("irisB"), P.Iris[2]);
	for (int32 f = 0; f < CreatorFaceShapeCount; ++f)
	{
		if (IsLifelikeOn() && !CreatorFaceShapes[f].bBody)
		{
			Look.Values.Remove(CreatorFaceShapes[f].Key);  // their own roll, round the new people's average
			continue;
		}
		Look.Values.Add(CreatorFaceShapes[f].Key, P.FaceShape[f]);
	}
}

FString CreatorPeople::EthnicFeatureKey(int32 Index)
{
	return Index == 0 ? TEXT("ethAfrican") : (Index == 1 ? TEXT("ethAsian") : FString());
}

FString CreatorPeople::EthnicFeatureLabel(int32 Index)
{
	return Index == 0 ? TEXT("African features") : (Index == 1 ? TEXT("East Asian features") : FString());
}

int32 CreatorPeople::HairStyleCount()
{
	return CreatorHairStyleCount;
}

FString CreatorPeople::HairStyleLabel(int32 Index)
{
	return Index >= 0 && Index < HairStyleCount() ? FString(UTF8_TO_TCHAR(CreatorHairStyles[Index].Label)) : FString();
}

bool CreatorPeople::HasHairStyle(int32 Index, const ASimPawnActor& Pawn)
{
	if (Index < 0 || Index >= HairStyleCount())
	{
		return false;
	}
	const FCreatorHairStyle& Style = CreatorHairStyles[Index];
	const USkeletalMeshComponent* Mesh = Pawn.GetMakeHumanMesh();
	if (!Mesh)
	{
		return !Style.Wigs;
	}
	// Every style for everyone the player makes (sneed 2026-12-10: "just add all the metahuman hairs": the men's MetaHuman
	// cuts were hidden from women and the women's from men; every groom is grown on both bases). Random people still
	// get the styles of their sex (CreatorHairFits in the random pick). Only a far-off hair mesh the base has is needed.
	return !Style.Wigs || !CreatorHairWig(Style, Mesh->GetMaterialSlotNames()).IsEmpty();
}
