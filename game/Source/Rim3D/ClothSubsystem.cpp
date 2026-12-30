#include "ClothSubsystem.h"

#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "ColonySim/ClothText.h"
#include "ColonySim/ClothVec.h"
#include "ColonySim/Unclip.h"
#include "Animation/MorphTarget.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "ReferenceSkeleton.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TextureResource.h"
#if WITH_EDITOR
#include "TextureCompiler.h"
#endif
#include "UObject/UObjectIterator.h"

#include "ClothShared.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "WetnessShared.h"
#include "WetnessSubsystem.h"

#include <algorithm>
#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogCloth, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GClothQuality(
		TEXT("Gfx.Cloth"), 2, TEXT("Loose cloth: 0 hangs still, 1 blows in the wind, 2 also really simulated near the camera, with people brushing it aside."), ECVF_Default);
	TAutoConsoleVariable<float> GClothNear(
		TEXT("Cloth.Near"), 16.0f, TEXT("Cloth within this many metres of the camera is simulated (Gfx.Cloth 2)."), ECVF_Default);
	TAutoConsoleVariable<int32> GClothSlots(
		TEXT("Cloth.Slots"), 12, TEXT("The most hanging cloths simulated at once (up to 18)."), ECVF_Default);

	TAutoConsoleVariable<float> GClothWornNear(
		TEXT("Cloth.WornNear"), 9.0f, TEXT("Coat tails and skirts of people within this many metres of the camera are simulated, up to 6 garments (Gfx.Cloth 2)."), ECVF_Default);

	/** Seconds a garment takes to go live or back. */
	constexpr float ClothWornEase = 0.5f;
	/** A body that jumps further than this in a frame (metres) was put somewhere else: its clothes start again there. */
	constexpr float ClothWornJump = 1.0f;

	/** Seconds between looks for components of models with cloth, and for the pieces near the camera. */
	constexpr double ClothFindEvery = 2.0;
	constexpr double ClothGatherEvery = 0.4;
	/** The longest step taken at once: slower frames slow the cloth down a little instead of costing more. */
	constexpr float ClothLongestStep = 1.0f / 25.0f;
	/** Substeps for each sixtieth of a second: enough to stay near its size in a storm (the cloth tool's --stats 10). */
	constexpr int32 ClothSubsteps = 10;
	/** The clock starts again after this many films: both ends show the same. */
	constexpr double ClothClockFilms = 512.0;

	FAutoConsoleCommandWithWorld GClothDump(TEXT("Cloth.Dump"), TEXT("Says how much cloth is moving and what it costs."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (const UClothSubsystem* Cloth = World ? World->GetSubsystem<UClothSubsystem>() : nullptr)
			{
				UE_LOG(LogCloth, Display, TEXT("%s"), *Cloth->Describe());
			}
		}));

	colony::cloth::Vec ClothMetres(const FVector& At)
	{
		return {static_cast<float>(At.X * 0.01), static_cast<float>(At.Y * 0.01), static_cast<float>(At.Z * 0.01)};
	}
}

TStatId UClothSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UClothSubsystem, STATGROUP_Tickables);
}

bool UClothSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UClothSubsystem::Deinitialize()
{
	if (bStepping)
	{
		Step.Wait();
		bStepping = false;
	}
	Super::Deinitialize();
}

TArray<FSoftObjectPath> UClothSubsystem::GetModels() const
{
	TArray<FSoftObjectPath> Out;
	Models.GetKeys(Out);
	Out.Sort([](const FSoftObjectPath& A, const FSoftObjectPath& B) { return A.ToString() < B.ToString(); });
	return Out;
}

FString UClothSubsystem::Describe() const
{
	return FString::Printf(TEXT("Cloth: assets %s, %d kinds of model with cloth, %d components of them here, %d cloths near, %d simulated and %d garments in %.2f ms, most moved %.3f m"),
		bReady ? TEXT("found") : TEXT("missing"), Models.Num(), Components.Num(), static_cast<int32>(Wants.size()), LiveCount, WornCount, StepSeconds * 1000.0, MostMoved);
}

bool UClothSubsystem::LoadModels()
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	const TSharedPtr<FJsonObject>* List = nullptr;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectContentDir(), ClothShared::ModelsFile)) ||
		!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid() || !Root->TryGetObjectField(TEXT("models"), List))
	{
		return false;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : (*List)->Values)
	{
		const TSharedPtr<FJsonObject>* One = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Pieces = nullptr;
		if (!Entry.Value->TryGetObject(One) || !(*One)->TryGetArrayField(TEXT("pieces"), Pieces))
		{
			continue;
		}
		FModel& Model = Models.Add(FSoftObjectPath(Entry.Key));
		for (const TSharedPtr<FJsonValue>& Value : *Pieces)
		{
			const TSharedPtr<FJsonObject> Said = Value->AsObject();
			colony::cloth::PieceFound& Piece = Model.Pieces.AddDefaulted_GetRef();
			Piece.hang = Said->GetIntegerField(TEXT("hang"));
			Piece.width = static_cast<float>(Said->GetNumberField(TEXT("width")));
			Piece.height = static_cast<float>(Said->GetNumberField(TEXT("height")));
			Piece.yaw = static_cast<float>(Said->GetNumberField(TEXT("yaw")));
			Piece.top = {static_cast<float>(Said->GetNumberField(TEXT("x"))), static_cast<float>(Said->GetNumberField(TEXT("y"))), static_cast<float>(Said->GetNumberField(TEXT("z")))};
		}
		Model.Pieces.RemoveAll([this](const colony::cloth::PieceFound& Piece) { return Piece.hang < 0 || Piece.hang >= static_cast<int32>(Rules.hangs.size()); });
	}
	return !Models.IsEmpty();
}

void UClothSubsystem::Load()
{
	bTried = true;
	WindCollection = LoadObject<UMaterialParameterCollection>(nullptr, ClothShared::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	WeatherCollection = LoadObject<UMaterialParameterCollection>(nullptr, WetnessShared::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	Picture = LoadObject<UTexture2D>(nullptr, ClothShared::LivePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!WindCollection || !WeatherCollection || !Picture)
	{
		UE_LOG(LogCloth, Display, TEXT("No cloth assets (run the art step cloth-art): cloth stays as its models have it"));
		return;
	}
#if WITH_EDITOR
	// In an editor build a loaded texture may still be building in the background, with a stand-in of another size (as with the
	// weather's cover, WetnessSubsystem.cpp): wait for it, once, or the films below are taken for old ones.
	UTexture* Compiling = Picture.Get();
	FTextureCompilingManager::Get().FinishCompilation(MakeArrayView(&Compiling, 1));
#endif
	FString Text;
	std::string Error;
	const FString RulesFile = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT(".."), TEXT("data/defs/Rules/ClothRules.json")));
	FFileHelper::LoadFileToString(Text, *RulesFile);
	const std::string Plain(TCHAR_TO_UTF8(*Text));
	if (!colony::cloth::readRules(Plain, Rules, Error) || !colony::cloth::readMotionShape(Plain, Film.shape) || !LoadModels())
	{
		UE_LOG(LogCloth, Warning, TEXT("The cloth rules or the list of models cannot be read: %s"), UTF8_TO_TCHAR(Error.c_str()));
		return;
	}
	FString PiecesText;
	FFileHelper::LoadFileToString(PiecesText, *FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / ClothShared::PiecesFile));
	if (!colony::cloth::readWornRules(std::string(TCHAR_TO_UTF8(*PiecesText)), WornRules, Error))
	{
		UE_LOG(LogCloth, Warning, TEXT("Loose clothes keep still: %s"), UTF8_TO_TCHAR(Error.c_str()));
	}
	Film.hangs = static_cast<int>(Rules.hangs.size());
	TArray<uint8> Bytes;
	const size_t Points = static_cast<size_t>(Film.width()) * static_cast<size_t>(Film.height());
	if (!FFileHelper::LoadFileToArray(Bytes, *FPaths::Combine(FPaths::ProjectContentDir(), ClothShared::FilmFile)) ||
		static_cast<size_t>(Bytes.Num()) != Points * sizeof(colony::cloth::Vec) || Picture->GetSizeX() != Film.shape.cols * 2 ||
		Picture->GetSizeY() != colony::cloth::kLiveTop + colony::cloth::kLiveSlots * Film.shape.rows)
	{
		UE_LOG(LogCloth, Warning, TEXT("The cloth films are of other rules (run the art step cloth-art): near cloth is not simulated; the film %d bytes of %lld, the live picture %d x %d of %d x %d"),
			Bytes.Num(), static_cast<int64>(Points * sizeof(colony::cloth::Vec)), Picture->GetSizeX(), Picture->GetSizeY(), Film.shape.cols * 2,
			colony::cloth::kLiveTop + colony::cloth::kLiveSlots * Film.shape.rows);
		return;
	}
	Film.film.resize(Points);
	FMemory::Memcpy(Film.film.data(), Bytes.GetData(), Bytes.Num());
	Texels.Init(FVector4f(0.0f, 0.0f, 0.0f, 0.0f), Picture->GetSizeX() * Picture->GetSizeY());
	bReady = true;
	UE_LOG(LogCloth, Display, TEXT("%d kinds of model with cloth, %d ways of hanging"), Models.Num(), Film.hangs);
}

void UClothSubsystem::FindComponents()
{
	Components.Reset();
	TMap<const UStaticMesh*, bool> Known;
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		const UStaticMesh* Mesh = It->GetWorld() == GetWorld() && It->IsRegistered() ? It->GetStaticMesh().Get() : nullptr;
		if (!Mesh)
		{
			continue;
		}
		const bool* Has = Known.Find(Mesh);
		if (!Has)
		{
			Has = &Known.Add(Mesh, Models.Contains(FSoftObjectPath(Mesh)));
		}
		if (*Has)
		{
			Components.Add(*It);
		}
	}
}

float UClothSubsystem::OpenAt(const FVector& Top, float Yaw) const
{
	// As ClothVertex.hlsl has it: the four cells about a point 0.7 m out of the front, blended.
	const UWetnessSubsystem* Cover = GetWorld()->GetSubsystem<UWetnessSubsystem>();
	const USimSubsystem* Sim = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!Cover || !Sim)
	{
		return 1.0f;
	}
	const FVector At = (Top - Sim->GetWorldOrigin()) * 0.01;
	const double X = At.X + FMath::Sin(Yaw) * 0.7 - 0.5;
	const double Y = At.Y - FMath::Cos(Yaw) * 0.7 - 0.5;
	const int32 X0 = FMath::FloorToInt32(X);
	const int32 Y0 = FMath::FloorToInt32(Y);
	double Open = 0.0;
	for (int32 K = 0; K < 4; ++K)
	{
		const int32 Dx = K & 1;
		const int32 Dy = K >> 1;
		if (At.Z >= Cover->CoverAt(X0 + Dx, Y0 + Dy) - 0.15)
		{
			Open += (Dx == 1 ? X - X0 : 1.0 - (X - X0)) * (Dy == 1 ? Y - Y0 : 1.0 - (Y - Y0));
		}
	}
	return static_cast<float>(Open);
}

void UClothSubsystem::Gather(const FVector& Eye, float Metres)
{
	Wants.clear();
	const auto Take = [this, &Eye, Metres](const UStaticMeshComponent* Component, const FTransform& Stands, const FModel& Model)
	{
		const float Yaw = static_cast<float>(FMath::DegreesToRadians(Stands.Rotator().Yaw));
		const FVector Scale = Stands.GetScale3D();
		// Only what stands upright and evenly scaled hangs the way the rule says; the rest keeps to the film.
		if (Stands.GetUnitAxis(EAxis::Z).Z < 0.99 || !Scale.AllComponentsEqual(0.02))
		{
			return;
		}
		for (int32 N = 0; N < Model.Pieces.Num(); ++N)
		{
			const colony::cloth::PieceFound& Found = Model.Pieces[N];
			const FVector Top = Stands.TransformPosition(FVector(Found.top.x, Found.top.y, Found.top.z) * 100.0);
			const FVector Middle = Top - FVector(0.0, 0.0, Found.height * 50.0 * Scale.Z);
			const float Far = static_cast<float>(FVector::Dist(Middle, Eye) * 0.01) - 0.5f * FMath::Max(Found.width, Found.height);
			if (Far > Metres)
			{
				continue;
			}
			colony::cloth::Live::Want Want;
			// The same cloth from one look to the next, also when another instance of the model goes.
			const FVector Pivot = Stands.GetLocation();
			Want.key = (static_cast<uint64_t>(GetTypeHash(FIntVector(FMath::RoundToInt32(Pivot.X), FMath::RoundToInt32(Pivot.Y), FMath::RoundToInt32(Pivot.Z)))) << 32) |
				(static_cast<uint64_t>(HashCombine(Component->GetUniqueID(), static_cast<uint32>(N))) | 1ULL);
			Want.distance = Far;
			Want.piece.hang = Found.hang;
			Want.piece.width = Found.width;
			Want.piece.height = Found.height;
			Want.piece.scale = static_cast<float>(Scale.Z);
			Want.piece.pivot = ClothMetres(Pivot);
			Want.piece.origin = ClothMetres(Top);
			Want.piece.yaw = Yaw + Found.yaw;
			Want.piece.open = OpenAt(Top, Want.piece.yaw);
			Want.piece.seed = colony::cloth::pieceSeed(Found.width, Found.height);
			Wants.push_back(Want);
		}
	};
	for (const TWeakObjectPtr<UStaticMeshComponent>& Weak : Components)
	{
		const UStaticMeshComponent* Component = Weak.Get();
		if (!Component || !Component->IsVisible() || !Component->GetStaticMesh())
		{
			continue;
		}
		const FModel* Model = Models.Find(FSoftObjectPath(Component->GetStaticMesh().Get()));
		if (!Model || Component->Bounds.ComputeSquaredDistanceFromBoxToPoint(Eye) > FMath::Square(Metres * 100.0f))
		{
			continue;
		}
		if (const UInstancedStaticMeshComponent* Many = Cast<UInstancedStaticMeshComponent>(Component))
		{
			const float Reach = Metres * 100.0f;
			for (const int32 Index : Many->GetInstancesOverlappingSphere(Eye, Reach, true))
			{
				FTransform Stands;
				if (Many->GetInstanceTransform(Index, Stands, true))
				{
					Take(Component, Stands, *Model);
				}
			}
		}
		else
		{
			Take(Component, Component->GetComponentTransform(), *Model);
		}
	}
	std::sort(Wants.begin(), Wants.end(), [](const colony::cloth::Live::Want& A, const colony::cloth::Live::Want& B) { return A.distance < B.distance; });
}

void UClothSubsystem::GatherBodies(const FVector& Eye, float Metres)
{
	Bodies.clear();
	BodyOf.clear();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Pawns)
	{
		return;
	}
	for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Pair : Pawns->GetPawns())
	{
		const ASimPawnActor* Pawn = Pair.Value;
		if (!Pawn || Pawn->IsHidden() || FVector::DistSquared(Pawn->GetActorLocation(), Eye) > FMath::Square((Metres + 4.0) * 100.0))
		{
			continue;
		}
		// The body as it is drawn, limbs and all; one plain shape from the shoulders to the knees until it has been measured.
		std::vector<colony::unclip::Tube> Tubes;
		std::vector<unsigned char> Trunk;
		if (Pawn->GetBodyTubes(Tubes, Trunk))
		{
			for (const colony::unclip::Tube& Tube : Tubes)
			{
				colony::cloth::Capsule Part;
				Part.a = {static_cast<float>(Tube.a.x * 0.01), static_cast<float>(Tube.a.y * 0.01), static_cast<float>(Tube.a.z * 0.01)};
				Part.b = {static_cast<float>(Tube.b.x * 0.01), static_cast<float>(Tube.b.y * 0.01), static_cast<float>(Tube.b.z * 0.01)};
				// Clothes are over the skin.
				Part.ra = static_cast<float>(Tube.ra * 0.01) + 0.015f;
				Part.rb = static_cast<float>(Tube.rb * 0.01) + 0.015f;
				Bodies.push_back(Part);
				BodyOf.push_back(Pair.Key);
			}
			continue;
		}
		const FVector Foot = Pawn->GetActorLocation();
		const FVector Up = Pawn->GetActorUpVector() * Pawn->GetActorScale3D().Z;
		colony::cloth::Capsule Body;
		Body.a = ClothMetres(Foot + Up * 35.0);
		Body.b = ClothMetres(Foot + Up * 140.0);
		Body.ra = 0.17f;
		Body.rb = 0.25f;
		Bodies.push_back(Body);
		BodyOf.push_back(Pair.Key);
	}
}

const colony::cloth::WornShell* UClothSubsystem::ShellOf(const USkeletalMesh& Mesh, const ASimPawnActor& Wearer, const colony::cloth::WornRule& Rule)
{
	const TArray<TPair<FName, float>> Shape = Wearer.GetShapeSliders();
	uint32 Key = 0;  // the same whatever order the sliders come in
	for (const TPair<FName, float>& Slider : Shape)
	{
		const int32 Step20 = FMath::RoundToInt32(Slider.Value * 20.0f);
		Key += Step20 == 0 ? 0 : HashCombineFast(GetTypeHash(Slider.Key), GetTypeHash(Step20));
	}
	const TPair<FObjectKey, uint32> At(FObjectKey(&Mesh), Key);
	if (const TUniquePtr<colony::cloth::WornShell>* Known = Shells.Find(At))
	{
		return (*Known)->cols > 0 ? Known->Get() : nullptr;
	}
	if (bShellMade)
	{
		return nullptr;  // one a look, so that a crowd arriving never costs a hitch
	}
	bShellMade = true;
	TUniquePtr<colony::cloth::WornShell>& Made = Shells.Add(At, MakeUnique<colony::cloth::WornShell>());
	const FSkeletalMeshRenderData* const Data = Mesh.GetResourceForRendering();
	if (!Data || Data->LODRenderData.Num() == 0)
	{
		return nullptr;
	}
	const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
	const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
	const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
	const uint32 Count = Positions.GetNumVertices();
	if (Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count)
	{
		return nullptr;
	}
	std::vector<colony::cloth::WornPoint> Points(Count);
	for (uint32 I = 0; I < Count; ++I)
	{
		Points[I].at = ClothMetres(FVector(Positions.VertexPosition(I)));
	}
	for (const TPair<FName, float>& Slider : Shape)
	{
		const UMorphTarget* const Morph = Mesh.FindMorphTarget(Slider.Key);
		if (!Morph || Morph->GetMorphLODModels().Num() == 0)
		{
			continue;
		}
		for (const FMorphTargetDelta& Delta : Morph->GetMorphLODModels()[0].Vertices)
		{
			if (Delta.SourceIdx < Count)
			{
				Points[Delta.SourceIdx].at = Points[Delta.SourceIdx].at + ClothMetres(FVector(Delta.PositionDelta * Slider.Value));
			}
		}
	}
	for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
	{
		for (uint32 I = Section.BaseVertexIndex; I < Section.BaseVertexIndex + Section.NumVertices && I < Count; ++I)
		{
			// The four that carry most of it.
			for (uint32 K = 0; K < Weights.GetMaxBoneInfluences(); ++K)
			{
				const float Weight = static_cast<float>(Weights.GetBoneWeight(I, K));
				const int32 Local = static_cast<int32>(Weights.GetBoneIndex(I, K));
				int32 Least = 0;
				for (int32 Q = 1; Q < 4; ++Q)
				{
					Least = Points[I].weights[Q] < Points[I].weights[Least] ? Q : Least;
				}
				if (Section.BoneMap.IsValidIndex(Local) && Weight > Points[I].weights[Least])
				{
					Points[I].weights[Least] = Weight;
					Points[I].bones[Least] = Section.BoneMap[Local];
				}
			}
		}
	}
	const FReferenceSkeleton& Ref = Mesh.GetRefSkeleton();
	float Hips = 0.95f;
	FTransform Pelvis = FTransform::Identity;
	for (int32 Bone = Ref.FindBoneIndex(TEXT("pelvis")); Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
	{
		Pelvis = Pelvis * Ref.GetRefBonePose()[Bone];
		Hips = static_cast<float>(Pelvis.GetLocation().Z * 0.01);
	}
	*Made = colony::cloth::WornShell::make(Points, Rule, Hips, Film.shape.cols, Film.shape.rows);
	UE_LOG(LogCloth, Display, TEXT("%s: loose from %.2f m down to %.2f m"), *Mesh.GetName(), Made->top, Made->bottom);
	return Made->cols > 0 ? Made.Get() : nullptr;
}

void UClothSubsystem::GatherWorn(const FVector& Eye, float Metres)
{
	bShellMade = false;
	for (FWorn& One : Worn)
	{
		One.bWanted = false;
	}
	const USimPawnSubsystem* const Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Pawns || Metres <= 0.0f || WornRules.empty())
	{
		return;
	}
	TArray<TPair<double, uint32>> Near;
	for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Pair : Pawns->GetPawns())
	{
		const double Far = Pair.Value && !Pair.Value->IsHidden() ? FVector::Dist(Pair.Value->GetActorLocation(), Eye) * 0.01 : TNumericLimits<double>::Max();
		if (Far < Metres)
		{
			Near.Emplace(Far, Pair.Key);
		}
	}
	Near.Sort([](const TPair<double, uint32>& A, const TPair<double, uint32>& B) { return A.Key < B.Key; });
	int32 Taken = 0;
	for (const TPair<double, uint32>& Person : Near)
	{
		const ASimPawnActor& Wearer = *Pawns->GetPawns()[Person.Value];
		for (const TObjectPtr<UMeshComponent>& Part : Wearer.GetWornMeshes())
		{
			USkeletalMeshComponent* const Mesh = Cast<USkeletalMeshComponent>(Part.Get());
			const USkeletalMesh* const Asset = Mesh && Mesh->IsVisible() ? Mesh->GetSkeletalMeshAsset() : nullptr;
			const colony::cloth::WornRule* const Rule = Asset ? colony::cloth::wornRuleFor(WornRules, std::string(TCHAR_TO_UTF8(*Asset->GetName()))) : nullptr;
			if (!Rule || Taken >= Worn.Num())
			{
				continue;
			}
			const colony::cloth::WornShell* const Shell = ShellOf(*Asset, Wearer, *Rule);
			if (!Shell)
			{
				continue;
			}
			++Taken;
			FWorn* Free = nullptr;
			FWorn* Has = nullptr;
			for (FWorn& One : Worn)
			{
				Has = One.Mesh == Mesh && One.Shell == Shell ? &One : Has;
				Free = !One.Shell ? &One : Free;
			}
			if (Has)
			{
				Has->bWanted = true;
			}
			else if (Free)
			{
				*Free = FWorn();
				Free->Mesh = Mesh;
				Free->Wearer = Person.Value;
				Free->Shell = Shell;
				Free->Fabric = Rules.fabric(Rule->fabric);
				Free->bWanted = true;
			}
		}
	}
}

void UClothSubsystem::DropWorn(FWorn& One)
{
	if (USkeletalMeshComponent* const Mesh = One.Mesh.Get())
	{
		Mesh->SetCustomPrimitiveDataFloat(ClothShared::WornSlotDataIndex, 0.0f);
	}
	One = FWorn();
}

void UClothSubsystem::CarryWorn()
{
	std::vector<colony::cloth::Vec> Now;
	for (int32 Slot = 0; Slot < Worn.Num(); ++Slot)
	{
		FWorn& One = Worn[Slot];
		if (!One.Shell)
		{
			continue;
		}
		const USkeletalMeshComponent* const Mesh = One.Mesh.Get();
		const USkeletalMesh* const Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		if (!Asset || !One.Fabric || (!One.bWanted && One.Share <= 0.0f))
		{
			DropWorn(One);
			continue;
		}
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		const TArray<FMatrix44f>& Unworn = Asset->GetRefBasesInvMatrix();
		if (One.Bones.empty())
		{
			One.Bones.resize(static_cast<size_t>(Ref.GetNum()));
		}
		TSet<int32> Used;
		for (const colony::cloth::WornPoint& Point : One.Shell->points)
		{
			for (int32 K = 0; K < 4; ++K)
			{
				if (Point.weights[K] > 0.0f && Unworn.IsValidIndex(Point.bones[K]) && Ref.IsValidIndex(Point.bones[K]))
				{
					Used.Add(Point.bones[K]);
				}
			}
		}
		for (const int32 Bone : Used)
		{
			const FMatrix Way = FMatrix(Unworn[Bone]) * Mesh->GetSocketTransform(Ref.GetBoneName(Bone), RTS_World).ToMatrixWithScale();
			const auto Axis = [&Way](const FVector& Of)
			{
				const FVector Goes = Way.TransformVector(Of);
				return colony::cloth::Vec{static_cast<float>(Goes.X), static_cast<float>(Goes.Y), static_cast<float>(Goes.Z)};
			};
			One.Bones[static_cast<size_t>(Bone)] = {Axis(FVector::XAxisVector), Axis(FVector::YAxisVector), Axis(FVector::ZAxisVector), ClothMetres(Way.GetOrigin())};
		}
		One.Shell->carry(One.Bones, Now);
		const bool bJumped = One.bStarted && !Now.empty() && colony::cloth::distance(Now[0], One.Carried[0]) > ClothWornJump;
		if (!One.bStarted || bJumped)
		{
			One.Sheet.wear(Now, One.Shell->reach, *One.Fabric, One.Shell->cols, One.Shell->rows, true);
			One.Share = 0.0f;
			One.bStarted = true;
		}
		else
		{
			One.Sheet.carry(Now);
		}
		One.Carried = Now;
		const colony::cloth::Vec Middle = Now[Now.size() / 2];
		const FVector World(Middle.x * 100.0, Middle.y * 100.0, Middle.z * 100.0);
		const float Open = OpenAt(World, 0.0f);
		const float Speed = Weather.strength * Open * (1.0f + Weather.gustShare * colony::cloth::gustAt(Weather, Middle.x, Middle.y)) * colony::cloth::kWindMetres;
		One.Air = {Speed * Weather.dirX, Speed * Weather.dirY, 0.0f};
		// The wearer's own body a little in, for the garment is cut close to it; everyone else's as it is.
		One.Shapes.capsules.clear();
		for (size_t N = 0; N < Bodies.size(); ++N)
		{
			colony::cloth::Capsule Body = Bodies[N];
			if (colony::cloth::distance(Body.a, Middle) > 2.0f)
			{
				continue;
			}
			if (BodyOf[N] == One.Wearer)
			{
				Body.ra = 0.92f * (Body.ra - 0.015f);
				Body.rb = 0.92f * (Body.rb - 0.015f);
			}
			One.Shapes.capsules.push_back(Body);
		}
	}
}

void UClothSubsystem::StepWorn(FWorn& One, float Seconds) const
{
	const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Seconds * 60.0f - 0.01f));
	colony::cloth::Wind Air;
	Air.velocity = One.Air;
	for (int32 K = 0; K < Steps; ++K)
	{
		const float Each = Seconds / static_cast<float>(Steps);
		One.Sheet.step(Each, Weather.clock + Each * static_cast<float>(K), Air, One.Shapes, Weather.wet, ClothSubsteps);
	}
	const std::vector<colony::cloth::Vec>& Now = One.Sheet.points();
	One.Off.resize(Now.size());
	for (size_t N = 0; N < Now.size(); ++N)
	{
		One.Off[N] = Now[N] - One.Carried[N];
	}
	colony::cloth::wornTurns(*One.Shell, One.Carried, Now, One.Turns);
	One.Share = FMath::Clamp(One.Share + (One.bWanted ? Seconds : -Seconds) / ClothWornEase, 0.0f, 1.0f);
}

void UClothSubsystem::ShowWorn(int32 Slot, FWorn& One)
{
	const int32 Cols = Film.shape.cols;
	const int32 Wide = Cols * 2;
	USkeletalMeshComponent* const Mesh = One.Mesh.Get();
	if (!One.Shell || !Mesh || One.Off.size() != One.Shell->points.size())
	{
		Texels[Slot] = FVector4f(0.0f, 0.0f, 0.0f, 0.0f);
		One.bShown = false;
		return;
	}
	Texels[Slot] = FVector4f(One.Shell->widest, 0.0f, 0.0f, One.Share);
	Texels[Wide + Slot] = FVector4f(One.Shell->middleX, One.Shell->middleY, One.Shell->top, One.Shell->bottom);
	for (int32 Row = 0; Row < Film.shape.rows; ++Row)
	{
		FVector4f* const Line = &Texels[(colony::cloth::kLiveTop + Slot * Film.shape.rows + Row) * Wide];
		for (int32 Col = 0; Col < Cols; ++Col)
		{
			const size_t N = static_cast<size_t>(Row * Cols + Col);
			const FVector4f Here(One.Off[N].x, One.Off[N].y, One.Off[N].z, colony::cloth::wornPack(One.Turns[N]));
			Line[Cols + Col] = One.bShown ? Line[Col] : Here;
			Line[Col] = Here;
		}
	}
	if (!One.bShown)
	{
		Mesh->SetCustomPrimitiveDataFloat(ClothShared::WornSlotDataIndex, static_cast<float>(Slot + 1));
	}
	One.bShown = true;
}

void UClothSubsystem::Launch(float Seconds, int32 Slots)
{
	if (StartedSlots != Slots)
	{
		Live.start(Rules, Film, Slots);
		StartedSlots = Slots;
	}
	CarryWorn();
	bStepping = true;
	Step = UE::Tasks::Launch(TEXT("ClothStep"), [this, Seconds]()
	{
		const double Before = FPlatformTime::Seconds();
		Live.update(Wants, Bodies, Weather, Seconds, ClothSubsteps, [](int Count, const std::function<void(int)>& Work)
		{
			ParallelFor(Count, [&Work](int32 N) { Work(N); }, EParallelForFlags::Unbalanced);
		});
		ParallelFor(Worn.Num(), [this, Seconds](int32 N)
		{
			if (Worn[N].bStarted)
			{
				StepWorn(Worn[N], Seconds);
			}
		}, EParallelForFlags::Unbalanced);
		StepSeconds = FPlatformTime::Seconds() - Before;
	});
}

void UClothSubsystem::Show()
{
	const int32 Cols = Film.shape.cols;
	const int32 Rows = Film.shape.rows;
	const int32 Wide = Cols * 2;
	const std::vector<colony::cloth::Live::Slot>& Slots = Live.slots();
	LiveCount = 0;
	MostMoved = 0.0f;
	int32 Used = 0;
	WornCount = 0;
	for (int32 S = 0; S < Worn.Num(); ++S)
	{
		ShowWorn(S, Worn[S]);
		if (Worn[S].bShown)
		{
			++WornCount;
			Used = S + 1;
		}
	}
	for (int32 N = 0; N < static_cast<int32>(Slots.size()); ++N)
	{
		const int32 S = colony::cloth::kWornSlots + N;
		const colony::cloth::Live::Slot& Slot = Slots[N];
		const bool bFull = Slot.key != 0 && Slot.off.size() == static_cast<size_t>(Cols * Rows);
		const colony::cloth::Vec& Pivot = Slot.piece.pivot;
		const bool bSame = bFull && Texels[S].W > 0.0f && FMath::IsNearlyEqual(Texels[S].X, Pivot.x * 100.0f, 0.5f) && FMath::IsNearlyEqual(Texels[S].Y, Pivot.y * 100.0f, 0.5f) &&
			Texels[Wide + S].X == Slot.piece.width && Texels[Wide + S].Y == Slot.piece.height;
		Texels[S] = bFull ? FVector4f(Pivot.x * 100.0f, Pivot.y * 100.0f, Pivot.z * 100.0f, Slot.share) : FVector4f(0.0f, 0.0f, 0.0f, 0.0f);
		Texels[Wide + S] = FVector4f(Slot.piece.width, Slot.piece.height, 0.0f, 0.0f);
		if (!bFull)
		{
			continue;
		}
		++LiveCount;
		Used = S + 1;
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			FVector4f* const Now = &Texels[(colony::cloth::kLiveTop + S * Rows + Row) * Wide];
			for (int32 Col = 0; Col < Cols; ++Col)
			{
				const colony::cloth::Vec& Off = Slot.off[static_cast<size_t>(Row * Cols + Col)];
				const FVector4f Here(Off.x, Off.y, Off.z, 1.0f);
				Now[Cols + Col] = bSame ? Now[Col] : Here;
				Now[Col] = Here;
				if (bSame)
				{
					MostMoved = FMath::Max(MostMoved, FVector3f::Dist(FVector3f(Here), FVector3f(Now[Cols + Col])));
				}
			}
		}
	}
	// The rows of the slots in use, and once more those that have just emptied.
	const int32 Send = FMath::Max(Used, SentSlots);
	SentSlots = Used;
	if (Send == 0 || !Picture->GetResource())
	{
		return;
	}
	const int32 High = colony::cloth::kLiveTop + Send * Rows;
	TArray<FVector4f>* const Copy = new TArray<FVector4f>(Texels.GetData(), High * Wide);
	const FUpdateTextureRegion2D* const Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Wide, High);
	Picture->UpdateTextureRegions(0, 1, Region, Wide * sizeof(FVector4f), sizeof(FVector4f), reinterpret_cast<uint8*>(Copy->GetData()),
		[Copy](uint8*, const FUpdateTextureRegion2D* Regions)
		{
			delete Copy;
			delete Regions;
		});
}

void UClothSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bTried)
	{
		Load();
	}
	UMaterialParameterCollectionInstance* const Go = WindCollection ? GetWorld()->GetParameterCollectionInstance(WindCollection) : nullptr;
	if (!Go)
	{
		return;
	}
	const int32 Quality = GClothQuality.GetValueOnGameThread();
	const float Dt = FMath::Clamp(DeltaTime, 0.0f, 0.25f);
	const float Round = Film.shape.period * static_cast<float>(ClothClockFilms);
	if (bStepping)
	{
		Step.Wait();
		bStepping = false;
		Show();
	}
	Clock += Dt;
	if (Clock > Round)
	{
		Clock -= Round;
	}
	Go->SetVectorParameterValue(ClothShared::GoParam,
		FLinearColor(static_cast<float>(Clock), static_cast<float>(Clock) - Dt, Quality > 0 ? 2.0f : 1.0f, static_cast<float>(SentSlots)));

	const UMaterialParameterCollectionInstance* const Wet = WeatherCollection ? GetWorld()->GetParameterCollectionInstance(WeatherCollection) : nullptr;
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	if (!bReady || !Wet || !Player || !Player->PlayerCameraManager)
	{
		return;
	}
	const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
	const float Metres = Quality > 1 ? FMath::Max(0.0f, GClothNear.GetValueOnGameThread()) : 0.0f;
	const double Now = FPlatformTime::Seconds();
	if (Quality > 1 && Now >= NextFind)
	{
		NextFind = Now + ClothFindEvery;
		FindComponents();
	}
	if (Now >= NextGather)
	{
		NextGather = Now + ClothGatherEvery;
		if (Quality > 1)
		{
			Gather(Eye, Metres);
		}
		else
		{
			Wants.clear();
		}
		GatherWorn(Eye, Quality > 1 ? FMath::Max(0.0f, GClothWornNear.GetValueOnGameThread()) : 0.0f);
	}
	bool bWorn = false;
	for (const FWorn& One : Worn)
	{
		bWorn = bWorn || One.Shell != nullptr;
	}
	if (Wants.empty() && LiveCount == 0 && !bWorn)
	{
		return;
	}
	GatherBodies(Eye, Metres);
	FLinearColor A;
	FLinearColor B;
	float Water = 0.0f;
	Go->GetVectorParameterValue(TEXT("WindA"), A);
	Go->GetVectorParameterValue(TEXT("WindB"), B);
	Wet->GetScalarParameterValue(WetnessShared::WetnessParam, Water);
	Weather.dirX = A.R;
	Weather.dirY = A.G;
	Weather.strength = A.B;
	Weather.gustPhase = A.A;
	Weather.gustWave = B.R * 100.0f;
	Weather.gustShare = B.G;
	Weather.clock = static_cast<float>(Clock);
	Weather.wet = Water;
	Launch(FMath::Min(Dt, ClothLongestStep), FMath::Clamp(GClothSlots.GetValueOnGameThread(), 1, colony::cloth::kLiveSlots - colony::cloth::kWornSlots));
}
