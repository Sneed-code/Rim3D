#include "ClothSubsystem.h"

#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "ColonySim/ClothText.h"
#include "ColonySim/ClothVec.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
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
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TextureResource.h"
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
	const TCHAR* const ClothWindPath = TEXT("/Game/Rim3D/Generated/Foliage/MPC_Wind.MPC_Wind");

	TAutoConsoleVariable<int32> GClothQuality(
		TEXT("Gfx.Cloth"), 2, TEXT("Loose cloth: 0 hangs still, 1 blows in the wind, 2 also really simulated near the camera, with people brushing it aside."), ECVF_Default);
	TAutoConsoleVariable<float> GClothNear(
		TEXT("Cloth.Near"), 16.0f, TEXT("Cloth within this many metres of the camera is simulated (Gfx.Cloth 2)."), ECVF_Default);
	TAutoConsoleVariable<int32> GClothSlots(
		TEXT("Cloth.Slots"), 12, TEXT("The most cloths simulated at once (up to 24)."), ECVF_Default);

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

FString UClothSubsystem::Describe() const
{
	return FString::Printf(TEXT("Cloth: assets %s, %d kinds of model with cloth, %d components of them here, %d cloths near, %d simulated in %.2f ms, most moved %.3f m"),
		bReady ? TEXT("found") : TEXT("missing"), Models.Num(), Components.Num(), static_cast<int32>(Wants.size()), LiveCount, StepSeconds * 1000.0, MostMoved);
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
	Collection = LoadObject<UMaterialParameterCollection>(nullptr, ClothShared::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	WindCollection = LoadObject<UMaterialParameterCollection>(nullptr, ClothWindPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	WeatherCollection = LoadObject<UMaterialParameterCollection>(nullptr, WetnessShared::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	Picture = LoadObject<UTexture2D>(nullptr, ClothShared::LivePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Collection || !WindCollection || !WeatherCollection || !Picture)
	{
		UE_LOG(LogCloth, Display, TEXT("No cloth assets (run the art step cloth-art): cloth stays as its models have it"));
		return;
	}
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
	Film.hangs = static_cast<int>(Rules.hangs.size());
	TArray<uint8> Bytes;
	const size_t Points = static_cast<size_t>(Film.width()) * static_cast<size_t>(Film.height());
	if (!FFileHelper::LoadFileToArray(Bytes, *FPaths::Combine(FPaths::ProjectContentDir(), ClothShared::FilmFile)) ||
		static_cast<size_t>(Bytes.Num()) != Points * sizeof(colony::cloth::Vec) || Picture->GetSizeX() != Film.shape.cols * 2 ||
		Picture->GetSizeY() != colony::cloth::kLiveTop + colony::cloth::kLiveSlots * Film.shape.rows)
	{
		UE_LOG(LogCloth, Warning, TEXT("The cloth films are of other rules (run the art step cloth-art): near cloth is not simulated"));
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
	const USimSubsystem* Sim = GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<USimSubsystem>() : nullptr;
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
		// Shoulders to knees, leaning as the body does. Heads and hands are too small to matter to a sheet.
		const FVector Foot = Pawn->GetActorLocation();
		const FVector Up = Pawn->GetActorUpVector() * Pawn->GetActorScale3D().Z;
		colony::cloth::Capsule Body;
		Body.a = ClothMetres(Foot + Up * 35.0);
		Body.b = ClothMetres(Foot + Up * 140.0);
		Body.ra = 0.17f;
		Body.rb = 0.25f;
		Bodies.push_back(Body);
	}
}

void UClothSubsystem::Launch(float Seconds, int32 Slots)
{
	if (StartedSlots != Slots)
	{
		Live.start(Rules, Film, Slots);
		StartedSlots = Slots;
	}
	bStepping = true;
	Step = UE::Tasks::Launch(TEXT("ClothStep"), [this, Seconds]()
	{
		const double Before = FPlatformTime::Seconds();
		Live.update(Wants, Bodies, Weather, Seconds, ClothSubsteps, [](int Count, const std::function<void(int)>& Work)
		{
			ParallelFor(Count, [&Work](int32 N) { Work(N); }, EParallelForFlags::Unbalanced);
		});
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
	for (int32 S = 0; S < static_cast<int32>(Slots.size()); ++S)
	{
		const colony::cloth::Live::Slot& Slot = Slots[S];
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
	UMaterialParameterCollectionInstance* const Go = Collection ? GetWorld()->GetParameterCollectionInstance(Collection) : nullptr;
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

	const UMaterialParameterCollectionInstance* const Wind = WindCollection ? GetWorld()->GetParameterCollectionInstance(WindCollection) : nullptr;
	const UMaterialParameterCollectionInstance* const Wet = WeatherCollection ? GetWorld()->GetParameterCollectionInstance(WeatherCollection) : nullptr;
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	if (!bReady || !Wind || !Wet || !Player || !Player->PlayerCameraManager)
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
	}
	if (Wants.empty() && LiveCount == 0)
	{
		return;
	}
	GatherBodies(Eye, Metres);
	FLinearColor A;
	FLinearColor B;
	float Water = 0.0f;
	Wind->GetVectorParameterValue(TEXT("WindA"), A);
	Wind->GetVectorParameterValue(TEXT("WindB"), B);
	Wet->GetScalarParameterValue(WetnessShared::WetnessParam, Water);
	Weather.dirX = A.R;
	Weather.dirY = A.G;
	Weather.strength = A.B;
	Weather.gustPhase = A.A;
	Weather.gustWave = B.R * 100.0f;
	Weather.gustShare = B.G;
	Weather.clock = static_cast<float>(Clock);
	Weather.wet = Water;
	Launch(FMath::Min(Dt, ClothLongestStep), FMath::Clamp(GClothSlots.GetValueOnGameThread(), 1, colony::cloth::kLiveSlots));
}
