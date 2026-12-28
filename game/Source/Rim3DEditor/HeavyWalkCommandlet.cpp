#include "HeavyWalkCommandlet.h"

#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ReferenceSkeleton.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "ColonySim/HeavyWalk.h"

DEFINE_LOG_CATEGORY_STATIC(LogHeavyWalk, Log, All);

namespace
{
	colony::WalkVec HeavyWalkOut(const FVector& V)
	{
		return {V.X, V.Y, V.Z};
	}

	/** The model's skeleton at rest as the rule takes it, and the walk back as an animation of the same skeleton. */
	bool HeavyWalkMake(const FString& Model, const USkeletalMesh& Mesh, UAnimSequence& Pack, double ModelYaw, double WalkCm)
	{
		const FReferenceSkeleton& Ref = Mesh.GetRefSkeleton();
		TArray<FTransform> Rest;
		std::vector<colony::WalkBone> Bones;
		for (int32 Bone = 0; Bone < Ref.GetNum(); ++Bone)
		{
			const int32 Parent = Ref.GetParentIndex(Bone);
			Rest.Add(Parent == INDEX_NONE ? Ref.GetRefBonePose()[Bone] : Ref.GetRefBonePose()[Bone] * Rest[Parent]);
			colony::WalkBone One;
			One.name = TCHAR_TO_UTF8(*Ref.GetBoneName(Bone).ToString());
			One.parent = Parent;
			One.at = HeavyWalkOut(Rest[Bone].GetLocation());
			const FQuat Turn = Rest[Bone].GetRotation();
			One.turn = {Turn.X, Turn.Y, Turn.Z, Turn.W};
			Bones.push_back(One);
		}
		colony::HeavyWalkRules Rules;
		Rules.metresPerSecond = WalkCm * 0.01;
		const FVector Ahead = FRotator(0.0, -ModelYaw, 0.0).RotateVector(FVector::ForwardVector);
		const colony::HeavyWalk Walk = colony::makeHeavyWalk(Bones, HeavyWalkOut(FVector::UpVector), HeavyWalkOut(Ahead), 100.0, Rules);
		if (!Walk.ok)
		{
			UE_LOG(LogHeavyWalk, Warning, TEXT("%s: %s"), *Model, UTF8_TO_TCHAR(Walk.why.c_str()));
			return false;
		}
		FString Feet;
		for (const int Foot : Walk.feet)
		{
			Feet += TEXT(" ") + Ref.GetBoneName(Foot).ToString();
		}
		UE_LOG(LogHeavyWalk, Display, TEXT("%s: a step cycle of %.2f s at %.2f m/s, stride %.2f m, a standing foot slides %.1f cm, misses its place by %.1f cm, %d trunk bones, feet%s"),
			*Model, Walk.seconds, Walk.metresPerSecond, Walk.strideM, Walk.worstSlideM * 100.0, Walk.worstReachM * 100.0, static_cast<int32>(Walk.trunk.size()), *Feet);
		if (Walk.worstSlideM > 0.03 || Walk.worstReachM > 0.05 || Walk.seconds < 0.4 || Walk.seconds > 6.0)
		{
			UE_LOG(LogHeavyWalk, Warning, TEXT("%s: not a walk to use; it keeps its pack's own"), *Model);
			return false;
		}

		const FString AssetName = Model + TEXT("_HeavyWalk");
		const FString PackageName = TEXT("/Game/Rim3D/Generated/HeavyWalk/") + AssetName;
		UPackage* Package = CreatePackage(*PackageName);
		Package->FullyLoad();
		// A copy of the pack's own clip, so everything about it but the keys is as the pack has it.
		UAnimSequence* Clip = DuplicateObject<UAnimSequence>(&Pack, Package, *AssetName);
		Clip->SetFlags(RF_Public | RF_Standalone);
		Clip->bEnableRootMotion = false;
		const int32 Keys = static_cast<int32>(Walk.turns.front().size());
		IAnimationDataController& Controller = Clip->GetController();
		Controller.OpenBracket(FText::FromString(TEXT("Heavy walk")), false);
		Controller.RemoveAllBoneTracks(false);
		// The pack's own rate stays: the engine takes only a multiple or a factor of it (43 a second was refused, 2026-12-27), and a clip is told
		// its speed below anyway.
		const double PerSecond = FMath::Max(Clip->GetDataModel()->GetFrameRate().AsDecimal(), 1.0);
		Controller.SetNumberOfFrames(FFrameNumber(Keys - 1), false);
		for (int32 Bone = 0; Bone < Ref.GetNum(); ++Bone)
		{
			const FTransform Local = Ref.GetRefBonePose()[Bone];
			const int32 Parent = Ref.GetParentIndex(Bone);
			TArray<FVector3f> Places;
			TArray<FQuat4f> Turns;
			TArray<FVector3f> Scales;
			for (int32 Key = 0; Key < Keys; ++Key)
			{
				const colony::WalkTurn& Turn = Walk.turns[Bone][Key];
				Turns.Add(FQuat4f(FQuat(Turn[0], Turn[1], Turn[2], Turn[3]).GetNormalized()));
				// Only the bone that carries the legs moves in its parent; what it hangs on stays as it rests.
				FVector Place = Local.GetTranslation();
				if (Bone == Walk.body)
				{
					const colony::WalkVec& At = Walk.points[Bone][Key];
					const FVector World(At[0], At[1], At[2]);
					Place = Parent == INDEX_NONE ? World : Rest[Parent].InverseTransformPosition(World);
				}
				Places.Add(FVector3f(Place));
				Scales.Add(FVector3f(Local.GetScale3D()));
			}
			const FName Track = Ref.GetBoneName(Bone);
			Controller.AddBoneCurve(Track, false);
			if (!Controller.SetBoneTrackKeys(Track, Places, Turns, Scales, false))
			{
				UE_LOG(LogHeavyWalk, Warning, TEXT("%s: no keys for %s"), *Model, *Track.ToString());
				Controller.CloseBracket(false);
				return false;
			}
		}
		Controller.NotifyPopulated();
		Controller.CloseBracket(false);
		// At the pack's rate the keys walk slower or faster than the animal: the clip's own speed-up makes it the speed asked for.
		const double Made = Walk.strideM * 100.0 * PerSecond / (Keys - 1);
		Clip->RateScale = static_cast<float>(WalkCm / Made);
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Clip, *FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension()), Args);
	}
}

UHeavyWalkCommandlet::UHeavyWalkCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UHeavyWalkCommandlet::Main(const FString& Params)
{
	const FString Top = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("..")));
	FString Text;
	TSharedPtr<FJsonObject> Table;
	if (!FFileHelper::LoadFileToString(Text, *(Top / TEXT("assets/animal_art.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Table) || !Table.IsValid())
	{
		UE_LOG(LogHeavyWalk, Error, TEXT("Cannot read assets/animal_art.json"));
		return 1;
	}
	int32 Kept = 0;
	int32 Written = 0;
	for (const TSharedPtr<FJsonValue>& Value : Table->GetArrayField(TEXT("imports")))
	{
		const TSharedPtr<FJsonObject> Entry = Value->AsObject();
		const TSharedPtr<FJsonObject>* Heavy = nullptr;
		const TSharedPtr<FJsonObject>* Assets = nullptr;
		FString MeshPath, ClipPath;
		if (!Entry->TryGetObjectField(TEXT("heavyWalk"), Heavy) || !Entry->TryGetObjectField(TEXT("assets"), Assets) ||
			!(*Assets)->TryGetStringField(TEXT("mesh"), MeshPath) || !(*Assets)->TryGetStringField(TEXT("Walk"), ClipPath))
		{
			continue;
		}
		const FString Model = Entry->GetStringField(TEXT("model"));
		const USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *(MeshPath + TEXT(".") + FPaths::GetBaseFilename(MeshPath)));
		UAnimSequence* Pack = LoadObject<UAnimSequence>(nullptr, *(ClipPath + TEXT(".") + FPaths::GetBaseFilename(ClipPath)));
		double ModelYaw = -90.0;
		double WalkCm = 125.0;
		Entry->TryGetNumberField(TEXT("yaw"), ModelYaw);
		(*Heavy)->TryGetNumberField(TEXT("walkCm"), WalkCm);
		if (Mesh && Pack && HeavyWalkMake(Model, *Mesh, *Pack, ModelYaw, WalkCm))
		{
			++Written;
		}
		else
		{
			// Not a fault that stops an update: the game walks it on the pack's own clip.
			UE_LOG(LogHeavyWalk, Warning, TEXT("%s keeps its pack's own walk"), *Model);
			++Kept;
		}
	}
	// The step's own mark: with no walk made at all there would be no folder, and the update would take the step for failed.
	const FString Mark = FPaths::ProjectContentDir() / TEXT("Rim3D/Generated/HeavyWalk/made.txt");
	if (!FFileHelper::SaveStringToFile(FString::Printf(TEXT("%d made, %d keep their own\n"), Written, Kept), *Mark))
	{
		UE_LOG(LogHeavyWalk, Error, TEXT("Cannot write %s"), *Mark);
		return 1;
	}
	UE_LOG(LogHeavyWalk, Display, TEXT("HeavyWalk done: %d made, %d keep their own"), Written, Kept);
	return 0;
}
