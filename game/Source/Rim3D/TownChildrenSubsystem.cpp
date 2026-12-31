#include "TownChildrenSubsystem.h"

#include "SimSubsystem.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ReferenceSkeleton.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "ColonySim/Snapshot.h"
#include "ColonySim/TownChildren.h"

DEFINE_LOG_CATEGORY_STATIC(LogTownChildren, Log, All);

namespace
{
	/** In the order of colony::ChildPose. */
	const TCHAR* const TownChildrenClips[] = {TEXT("Idle"), TEXT("Walk"), TEXT("Run"), TEXT("Play"), TEXT("Sit")};
	constexpr float TownChildrenTurnRate = 300.0f;   // degrees a second
	constexpr float TownChildrenJumpM = 3.0f;        // a longer way in one step is a new place, not a walk
	constexpr float TownChildrenDrawCm = 16000.0f;   // further off a child is a dot

	/** Which way a mesh looks: from the heel to the ball of its feet, as it rests. */
	float TownChildrenForward(const USkeletalMesh& Mesh)
	{
		const FReferenceSkeleton& Ref = Mesh.GetRefSkeleton();
		const auto Place = [&Ref](const TCHAR* Name)
		{
			FTransform At = FTransform::Identity;
			for (int32 Bone = Ref.FindBoneIndex(FName(Name)); Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
			{
				At = At * Ref.GetRefBonePose()[Bone];
			}
			return At.GetLocation();
		};
		const FVector Way = Place(TEXT("ball_l")) - Place(TEXT("foot_l")) + Place(TEXT("ball_r")) - Place(TEXT("foot_r"));
		return Way.SizeSquared2D() > 0.01 ? static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X))) : 90.0f;
	}
}

bool UTownChildrenSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UTownChildrenSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTownChildrenSubsystem, STATGROUP_Tickables);
}

void UTownChildrenSubsystem::Deinitialize()
{
	Clear();
	Super::Deinitialize();
}

void UTownChildrenSubsystem::Clear()
{
	Figures.Reset();
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
}

void UTownChildrenSubsystem::ReadPaces()
{
	bPacesRead = true;
	FString Text;
	TSharedPtr<FJsonObject> Json;
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/town_children.json"));
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json.IsValid())
	{
		UE_LOG(LogTownChildren, Warning, TEXT("%s could not be read"), *File);
		return;
	}
	for (const TSharedPtr<FJsonValue>& Row : Json->GetArrayField(TEXT("children")))
	{
		const TSharedPtr<FJsonObject> Child = Row->AsObject();
		Paces.Add(Child->GetStringField(TEXT("name")),
			FVector2f(static_cast<float>(Child->GetNumberField(TEXT("walk"))), static_cast<float>(Child->GetNumberField(TEXT("run")))));
	}
}

FTownChildModel* UTownChildrenSubsystem::FindModel(const FString& Look)
{
	if (FTownChildModel* const Known = Models.Find(Look))
	{
		return Known->Mesh ? Known : nullptr;
	}
	if (!bPacesRead)
	{
		ReadPaces();
	}
	const auto PathOf = [&Look](const FString& Asset) { return FString::Printf(TEXT("/Game/Rim3D/Generated/Children/%s/%s.%s"), *Look, *Asset, *Asset); };
	FTownChildModel Model;
	Model.Mesh = LoadObject<USkeletalMesh>(nullptr, *PathOf(Look), nullptr, LOAD_Quiet | LOAD_NoWarn);
	for (const TCHAR* const Clip : TownChildrenClips)
	{
		UAnimSequence* const Loaded = LoadObject<UAnimSequence>(nullptr, *PathOf(Look + TEXT("_") + Clip), nullptr, LOAD_Quiet | LOAD_NoWarn);
		Model.Clips.Add(Loaded);
		bArtMissing = bArtMissing || !Loaded;
	}
	if (Model.Mesh)
	{
		Model.YawOffset = -TownChildrenForward(*Model.Mesh);
	}
	else
	{
		// Nobody is drawn rather than a stand-in: the art step makes them (tools/art_steps.json, child-art).
		UE_LOG(LogTownChildren, Warning, TEXT("No model for the child %s"), *Look);
		bArtMissing = true;
	}
	if (const FVector2f* const Pace = Paces.Find(Look))
	{
		Model.WalkPace = FMath::Max(Pace->X, 0.2f);
		Model.RunPace = FMath::Max(Pace->Y, 0.4f);
	}
	FTownChildModel& Kept = Models.Add(Look, MoveTemp(Model));
	return Kept.Mesh ? &Kept : nullptr;
}

void UTownChildrenSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* const World = GetWorld();
	const USimSubsystem* const Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	if (!Bridge || !Bridge->GetSim())
	{
		Clear();
		return;
	}
	if (SeenGeneration != Bridge->GetSimGeneration())
	{
		SeenGeneration = Bridge->GetSimGeneration();
		Clear();
	}
	const std::vector<colony::TownChildView>& Now = Bridge->GetCurrentSnapshot().children;
	const std::vector<colony::TownChildView>& Before = Bridge->GetPreviousSnapshot().children;
	if (Now.empty() && Figures.IsEmpty())
	{
		return;
	}
	if (!Holder)
	{
		FActorSpawnParameters Spawn;
		Spawn.ObjectFlags |= RF_Transient;
		Holder = World->SpawnActor<AActor>(Spawn);
		if (!Holder)
		{
			return;
		}
		USceneComponent* const Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	const int32 GameSpeed = Bridge->GetSpeed();
	const float Alpha = Bridge->GetBlendAlpha();
	TSet<int32> Seen;
	for (const colony::TownChildView& Child : Now)
	{
		const FString Look(UTF8_TO_TCHAR(Child.look.c_str()));
		FTownChildModel* const Model = FindModel(Look);
		if (!Model)
		{
			continue;
		}
		Seen.Add(Child.id);
		FTownChildFigure& Figure = Figures.FindOrAdd(Child.id);
		if (!Figure.Body)
		{
			USkeletalMeshComponent* const Body = NewObject<USkeletalMeshComponent>(Holder);
			Body->SetupAttachment(Holder->GetRootComponent());
			Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Body->SetGenerateOverlapEvents(false);
			Body->SetCanEverAffectNavigation(false);
			Body->bReceivesDecals = false;  // no blood, scorch or footprint decal ever lands on one
			Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
			Body->SetCullDistance(TownChildrenDrawCm);
			Body->SetSkeletalMesh(Model->Mesh);
			Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			Body->RegisterComponent();
			Figure.Body = Body;
			Figure.Look = Look;
			Figure.bNew = true;
		}
		else if (Figure.Look != Look)
		{
			Figure.Body->SetSkeletalMesh(Model->Mesh);
			Figure.Look = Look;
			Figure.Pose = -1;
		}

		// Between the last two steps, as pawns are.
		const colony::TownChildView* Last = nullptr;
		for (const colony::TownChildView& Other : Before)
		{
			Last = Other.id == Child.id ? &Other : Last;
		}
		const bool bWalked = Last && FMath::Square(Child.x - Last->x) + FMath::Square(Child.y - Last->y) < FMath::Square(TownChildrenJumpM);
		const float X = bWalked ? FMath::Lerp(Last->x, Child.x, Alpha) : Child.x;
		const float Y = bWalked ? FMath::Lerp(Last->y, Child.y, Alpha) : Child.y;
		const float Z = bWalked ? FMath::Lerp(Last->z, Child.z, Alpha) : Child.z;
		const float Wanted = FMath::RadiansToDegrees(Child.yaw);
		Figure.Yaw = Figure.bNew || !bWalked ? Wanted : FMath::FixedTurn(Figure.Yaw, Wanted, TownChildrenTurnRate * DeltaTime * GameSpeed);
		Figure.bNew = false;
		Figure.Body->SetWorldLocationAndRotation(Bridge->GetWorldOrigin() + FVector(X * 100.0, Y * 100.0, Z * 100.0),
			FRotator(0.0, Figure.Yaw + Model->YawOffset, 0.0));

		const int32 Pose = FMath::Clamp(static_cast<int32>(Child.pose), 0, Model->Clips.Num() - 1);
		if (Pose != Figure.Pose && Model->Clips[Pose])
		{
			Figure.Pose = Pose;
			Figure.Body->PlayAnimation(Model->Clips[Pose], true);
			if (UAnimSingleNodeInstance* const Single = Figure.Body->GetSingleNodeInstance())
			{
				// Not all of them in step.
				Single->SetPosition(FMath::Frac(Child.id * 0.37f) * Model->Clips[Pose]->GetPlayLength(), false);
			}
		}
		float Rate = 1.0f;
		if (Child.pose == colony::ChildPose::Walk || Child.pose == colony::ChildPose::Run)
		{
			// The feet keep up with the ground.
			Rate = FMath::Clamp(Child.speed / (Child.pose == colony::ChildPose::Run ? Model->RunPace : Model->WalkPace), 0.5f, 1.8f);
		}
		Figure.Body->SetPlayRate(Rate * GameSpeed);
	}
	for (auto It = Figures.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			// In at a door.
			if (It.Value().Body)
			{
				It.Value().Body->DestroyComponent();
			}
			It.RemoveCurrent();
		}
	}
}
