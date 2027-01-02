// The races drawn on a pawn (docs/design/races.md "The looks"): ASimPawnActor::SetRace. The pawn stays the pawn; this turns on the
// shapes its body has for that race, lays the race's skin over its own, and hangs one mesh (horns, tusks, claws, a tail, fur) on its
// pose. How long its arms and how big its hands and feet are goes with its build (CreatorApply, colony::BodyPose).
#include "PawnActor.h"

#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "KinArt.h"
#include "MakeHumanArt.h"
#include "LifelikePeople.h"
#include "RaceArt.h"

namespace
{
	/** A worn mesh reaching this far down (cm above the floor at rest) is a shoe; trousers end above it (as PawnKin.cpp). */
	constexpr double PawnRaceShoeCm = 1.0;
	/** How much of a long ear is left under a hat: its tip lies flat under the brim. */
	constexpr float PawnRaceEarUnderHat = 0.35f;

	FLinearColor PawnRaceLinear(const FLinearColor& Seen)
	{
		return FLinearColor::FromSRGBColor(Seen.ToFColor(false));
	}

	/** A colour of the race, as much lighter or warmer as this person's skin is against the race's usual one. */
	FLinearColor PawnRaceOwn(const FLinearColor& Seen, const FLinearColor& Skin, const FLinearColor& Usual)
	{
		const FLinearColor Colour = PawnRaceLinear(Seen);
		const FLinearColor Middle = PawnRaceLinear(Usual);
		const auto Part = [](float Value, float Now, float Then) { return FMath::Clamp(Value * FMath::Clamp(Now / FMath::Max(Then, 0.005f), 0.35f, 2.2f), 0.0f, 0.95f); };
		return FLinearColor(Part(Colour.R, Skin.R, Middle.R), Part(Colour.G, Skin.G, Middle.G), Part(Colour.B, Skin.B, Middle.B));
	}

	template <typename T>
	T* PawnRaceAsset(const TCHAR* Folder, const FString& Name)
	{
		return LoadObject<T>(nullptr, *MakeHumanAssetPath(Folder, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	void PawnRaceShape(USkeletalMeshComponent& Mesh, int32 Kind, const TCHAR* Part, float Weight)
	{
		Mesh.SetMorphTarget(*FString::Printf(TEXT("Race%s%s"), RaceKinds[Kind].Name, Part), Weight, false);
	}

	/** What a face of the race's own adds to shut its eyes: its lids are not where the pawn's were (the body has it where it is needed). */
	FName PawnRaceBlink(int32 Kind, int32 Face)
	{
		static FName Names[RaceCount][colony::kRaceFaces];
		FName& Name = Names[Kind][Face];
		if (Name.IsNone())
		{
			Name = *FString::Printf(TEXT("Race%sBlink%d"), RaceKinds[Kind].Name, Face);
		}
		return Name;
	}

	/** The race's own whole faces, for a race that has them. */
	void PawnRaceFaces(USkeletalMeshComponent& Mesh, int32 Kind, const colony::RaceFaceWeights& Weights)
	{
		const colony::RaceFace& Theirs = LifelikePeople::Race(Kind);
		const size_t Count = FMath::Min(Weights.size(), FMath::Max(Theirs.presets[0].size(), Theirs.presets[1].size()));
		for (size_t Face = 0; Face < Count; ++Face)
		{
			PawnRaceShape(Mesh, Kind, *FString::Printf(TEXT("Face%d"), static_cast<int32>(Face)), Weights[Face]);
			if (Weights[Face] == 0.0f)
			{
				Mesh.SetMorphTarget(PawnRaceBlink(Kind, static_cast<int32>(Face)), 0.0f);
			}
		}
	}
}

void ASimPawnActor::DestroyRace()
{
	if (RaceParts)
	{
		RaceParts->DestroyComponent();
		RaceParts = nullptr;
	}
	RaceSkins.Reset();
}

void ASimPawnActor::SetRace(int32 InRace, const FLinearColor& Skin, int32 EarCover, float Features, const colony::RaceFaceWeights& Faces)
{
	const USkeletalMesh* BodyMesh = MakeHumanMesh ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr;
	if (!BodyMesh)
	{
		return;
	}
	const int32 Wanted = FMath::Clamp(InRace, 0, RaceCount - 1);
	if (Wanted == 0 && Race == 0)
	{
		return;  // a human, as nearly everyone
	}
	RaceEarCover = EarCover;
	RaceFeatures = Features;
	RaceFaces = Faces;
	const FString Base = Looks.MakeHuman;
	// More of their face from the race's fiendish heads than from the others: then its skin is theirs too.
	bool bFiend = false;
	if (RaceHasFiends(Wanted))
	{
		const colony::RaceFace& Theirs = LifelikePeople::Race(Wanted);
		const int32 Count = static_cast<int32>(Theirs.presets[Looks.bFemale ? 0 : 1].size());
		float Worn[2] = {0.0f, 0.0f};
		for (int32 Face = 0; Face < FMath::Min(Count, colony::kRaceFaces); ++Face)
		{
			Worn[Face < Count - Theirs.fiendish ? 0 : 1] += Faces[Face];
		}
		bFiend = Worn[1] > Worn[0];
	}
	// The skin's own instances: another skin (2K or 4K) has not got the race's yet.
	TArray<UMaterialInstanceDynamic*, TInlineAllocator<4>> Skins;
	for (int32 I = 0; I < MakeHumanMesh->GetNumMaterials(); ++I)
	{
		UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(MakeHumanMesh->GetMaterial(I));
		if (Dynamic && Dynamic->Parent && Dynamic->Parent->GetName().StartsWith(MakeHumanSkinName(Base)))
		{
			Skins.Add(Dynamic);
		}
	}
	bool bSameSkins = Skins.Num() == RaceSkins.Num();
	for (int32 I = 0; I < Skins.Num() && bSameSkins; ++I)
	{
		bSameSkins = RaceSkins[I].Get() == Skins[I];
	}
	if (Race == Wanted && RaceBody.Get() == BodyMesh && bSameSkins && RaceSkin == Skin && bRaceLifelike == IsLifelikeOn() && bRaceFiend == bFiend)
	{
		UpdateRaceCover();
		return;
	}
	const bool bRemake = Race != Wanted || RaceBody.Get() != BodyMesh;
	const int32 Before = Race;
	Race = Wanted;
	RaceBody = BodyMesh;
	RaceSkin = Skin;
	bRaceLifelike = IsLifelikeOn();
	bRaceFiend = bFiend;
	if (bRemake)
	{
		DestroyRace();
		if (Before > 0)
		{
			for (const TCHAR* Part : {TEXT("Head"), TEXT("Body"), TEXT("Hands"), TEXT("Feet"), TEXT("Ears")})
			{
				PawnRaceShape(*MakeHumanMesh, Before, Part, 0.0f);
			}
			PawnRaceFaces(*MakeHumanMesh, Before, colony::RaceFaceWeights{});
		}
		if (RaceHasParts(Race))
		{
			USkeletalMesh* Mesh = PawnRaceAsset<USkeletalMesh>(RaceFolder, RacePartsName(Race, Base));
			if (!Mesh)
			{
				UE_LOG(LogTemp, Warning, TEXT("Race: no %s (the race-parts and race-art steps)"), *RacePartsName(Race, Base));
			}
			else
			{
				RaceParts = NewObject<USkeletalMeshComponent>(this);
				RaceParts->SetSkeletalMeshAsset(Mesh);
				RaceParts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				RaceParts->SetCanEverAffectNavigation(false);
				RaceParts->bReceivesDecals = false;
				RaceParts->SetupAttachment(MakeHumanMesh);
				RaceParts->RegisterComponent();
				RaceParts->SetLeaderPoseComponent(MakeHumanMesh);
				for (int32 I = 0; I < RaceParts->GetNumMaterials(); ++I)
				{
					RaceParts->CreateDynamicMaterialInstance(I);
				}
			}
		}
	}
	const FRaceKind& Kind = RaceKinds[Race];
	const FLinearColor Dark = PawnRaceOwn(Kind.Dark, Skin, Kind.Skin);
	const auto Coat = [&Kind](UMaterialInstanceDynamic& Material)
	{
		Material.SetScalarParameterValue(TEXT("KinOn"), Kind.bFur ? 1.0f : 0.0f);
		if (Kind.bFur)
		{
			Material.SetScalarParameterValue(TEXT("KinGuardHairs"), 1.0f);
			Material.SetScalarParameterValue(TEXT("KinTufts"), 1.0f);
			Material.SetVectorParameterValue(TEXT("KinAmount"), FLinearColor(1.0f, 1.0f, 1.0f));
			for (const FRaceCoat& Part : RaceCoat)
			{
				Material.SetVectorParameterValue(Part.Parameter, PawnRaceLinear(Part.Colour));
			}
		}
	};
	RaceSkins.Reset();
	for (UMaterialInstanceDynamic* Own : Skins)
	{
		RaceSkins.Add(Own);
		UTexture* Sheet = Race > 0 ? PawnRaceAsset<UTexture>(RaceFolder, RaceSheetName(Race, bRaceLifelike, Looks.bFemale, bRaceFiend)) : nullptr;
		UTexture* Relief = Sheet && bRaceLifelike && RaceHasHide(Race) ? PawnRaceAsset<UTexture>(RaceFolder, RaceReliefName(Race, Looks.bFemale, bRaceFiend)) : nullptr;
		Own->SetScalarParameterValue(TEXT("RaceOn"), Sheet ? 1.0f : 0.0f);
		if (Sheet)
		{
			Own->SetTextureParameterValue(TEXT("RaceSheet"), Sheet);
			Own->SetVectorParameterValue(TEXT("RaceDark"), Dark);
			Own->SetVectorParameterValue(TEXT("RacePale"), PawnRaceOwn(Kind.Pale, Skin, Kind.Skin));
			Own->SetVectorParameterValue(TEXT("RaceBlood"), Kind.Blood);
			Own->SetVectorParameterValue(TEXT("RaceFeel"), FLinearColor(Kind.Relief, Kind.Rough, Relief ? 1.0f : 0.0f));
			if (Relief)
			{
				Own->SetTextureParameterValue(TEXT("RaceRelief"), Relief);
			}
		}
		if (Kin.Kin <= 0)
		{
			Coat(*Own);
			if (Kind.bFur)
			{
				Own->SetTextureParameterValue(TEXT("KinCoat"), PawnRaceAsset<UTexture>(RaceFolder, RaceCoatName(Race)));
				Own->SetTextureParameterValue(TEXT("KinFur"), PawnRaceAsset<UTexture>(RaceFolder, RaceFurName(Race)));
				Own->SetTextureParameterValue(TEXT("KinHairs"), PawnRaceAsset<UTexture>(KinFolder, KinHairsName));
			}
		}
	}
	for (int32 I = 0; RaceParts && I < RaceParts->GetNumMaterials(); ++I)
	{
		if (UMaterialInstanceDynamic* Part = Cast<UMaterialInstanceDynamic>(RaceParts->GetMaterial(I)))
		{
			Coat(*Part);
			Part->SetVectorParameterValue(TEXT("RaceSkin"), Skin);
			Part->SetVectorParameterValue(TEXT("RaceDark"), Dark);
			Part->SetVectorParameterValue(TEXT("RaceHorn"), PawnRaceLinear(RaceHorn));
			Part->SetVectorParameterValue(TEXT("RaceTusk"), PawnRaceLinear(RaceTusk));
			Part->SetVectorParameterValue(TEXT("RaceClaw"), PawnRaceLinear(Kind.Claw));
			// The locks under clothes go with the skin they grow from: the same sheet says which.
			UTexture* Worn = nullptr;
			if (Kind.bFur && !Skins.IsEmpty() && Skins[0]->GetTextureParameterValue(TEXT("GarmentCover"), Worn) && Worn)
			{
				Part->SetTextureParameterValue(TEXT("GarmentCover"), Worn);
			}
		}
	}
	UpdateRaceCover();
	SetMakeHumanCoverBits(BodyCoverBits);  // the new parts take them too
	GarmentMorphHash = 0;                  // and the body's build
	SyncGarmentMorphs();
}

void ASimPawnActor::UpdateRaceBlink()
{
	if (Race <= 0 || !MakeHumanMesh || !RaceHasHide(Race))
	{
		return;
	}
	static const FName Lids[2] = {TEXT("Face_AK_eyeBlinkLeft"), TEXT("Face_AK_eyeBlinkRight")};
	const TMap<FName, float>& Curves = MakeHumanMesh->GetMorphTargetCurves();
	float Shut = 0.0f;
	for (const FName Lid : Lids)
	{
		// With MetaHuman's face shapes on, the same lid goes by its other name (FPawnFaceMocapLibrary::ToMetaHumanShapes).
		const float* Found = Curves.Find(Lid);
		if (!Found || *Found <= 0.0f)
		{
			Found = Curves.Find(Lid == Lids[0] ? FName(TEXT("Face_MH_eyeBlinkLeft")) : FName(TEXT("Face_MH_eyeBlinkRight")));
		}
		Shut += Found ? 0.5f * FMath::Clamp(*Found, 0.0f, 1.0f) : 0.0f;
	}
	const bool bHead = RaceEarCover < 2 && !(bSuitDrawn && bHeadwearDrawn);  // as UpdateRaceCover
	for (int32 Face = 0; Face < colony::kRaceFaces; ++Face)
	{
		const float Wanted = bHead ? Shut * RaceFaces[Face] : 0.0f;
		const FName Name = PawnRaceBlink(Race, Face);
		const float* Now = MakeHumanMesh->GetMorphTargetCurves().Find(Name);
		if (FMath::Abs((Now ? *Now : 0.0f) - Wanted) > 0.002f)
		{
			MakeHumanMesh->SetMorphTarget(Name, Wanted);
		}
	}
}

void ASimPawnActor::UpdateRaceCover()
{
	const USkeletalMesh* BodyMesh = MakeHumanMesh ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr;
	if (!BodyMesh || Race <= 0)
	{
		return;
	}
	// Gloves and shoes are made on the pawn's own hands and feet and grow with the skeleton's, so under them those are the pawn's. What a
	// piece covers is measured from its mesh at rest, as PawnKin.cpp does.
	bool bHands = bSuitDrawn;
	bool bFeet = bSuitDrawn;
	const FReferenceSkeleton& Ref = BodyMesh->GetRefSkeleton();
	const int32 Knuckle = Ref.FindBoneIndex(TEXT("middle_01_l"));
	const double Reach = Knuckle != INDEX_NONE ? FMath::Abs(FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Knuckle).GetLocation().X) : 1.0e6;
	for (const TObjectPtr<UMeshComponent>& Worn : WornMeshes)
	{
		const USkeletalMeshComponent* Skinned = Cast<USkeletalMeshComponent>(Worn.Get());
		if (const USkeletalMesh* Mesh = Skinned ? Skinned->GetSkeletalMeshAsset() : nullptr)
		{
			const FBox Box = Mesh->GetImportedBounds().GetBox();
			bHands |= FMath::Max(Box.Max.X, -Box.Min.X) > Reach;
			bFeet |= Box.Min.Z < PawnRaceShoeCm;
		}
	}
	// A closed helmet is made for the pawn's own head: under it the head is the pawn's. A hat leaves no room for horns.
	const bool bHead = RaceEarCover < 2 && !(bSuitDrawn && bHeadwearDrawn);
	const bool bHat = RaceEarCover > 0 || bHeadwearDrawn;
	PawnRaceShape(*MakeHumanMesh, Race, TEXT("Head"), bHead ? RaceFeatures : 0.0f);
	PawnRaceFaces(*MakeHumanMesh, Race, bHead ? RaceFaces : colony::RaceFaceWeights{});
	PawnRaceShape(*MakeHumanMesh, Race, TEXT("Ears"), !bHead ? 0.0f : bHat ? PawnRaceEarUnderHat : 1.0f);
	PawnRaceShape(*MakeHumanMesh, Race, TEXT("Body"), bSuitDrawn ? 0.0f : 1.0f);
	PawnRaceShape(*MakeHumanMesh, Race, TEXT("Hands"), bHands ? 0.0f : 1.0f);
	PawnRaceShape(*MakeHumanMesh, Race, TEXT("Feet"), bFeet ? 0.0f : 1.0f);
	for (int32 I = 0; RaceParts && I < RaceParts->GetNumMaterials(); ++I)
	{
		if (UMaterialInstanceDynamic* Part = Cast<UMaterialInstanceDynamic>(RaceParts->GetMaterial(I)))
		{
			// Shown or not, by place: head, tail, hands, feet; and horns on their own.
			Part->SetVectorParameterValue(TEXT("KinShow"), FLinearColor(bHead ? 1.0f : 0.0f, bSuitDrawn ? 0.0f : 1.0f, bHands ? 0.0f : 1.0f, bFeet ? 0.0f : 1.0f));
			Part->SetScalarParameterValue(TEXT("RaceHornsShown"), bHead && !bHat ? 1.0f : 0.0f);
		}
	}
}
