#include "WaterfallSubsystem.h"

#include "JoinedPictures.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyRocks.h"

DEFINE_LOG_CATEGORY_STATIC(LogWaterfall, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GWaterfallsEnable(TEXT("Waterfalls.Enable"), 1, TEXT("Draw the waterfalls off the mountains (docs/design/mountains.md)."));

	const TCHAR* const WaterfallWaterPath = TEXT("/Game/Rim3D/Generated/Water/M_Water.M_Water");
	const TCHAR* const WaterfallSheetPath = TEXT("/Game/Rim3D/Generated/Water/M_Waterfall.M_Waterfall");
	const TCHAR* const WaterfallMistPath = TEXT("/Game/Rim3D/Generated/Water/M_WaterfallMist.M_WaterfallMist");

	constexpr double WaterfallGravity = 9.81;    // m/s^2
	constexpr double WaterfallClearM = 0.12;     // the sheet starts this far out from the face
	constexpr int32 WaterfallRows = 28;
	constexpr int32 WaterfallColumns = 6;
	constexpr double WaterfallSoundRangeM = 160.0;

	struct FFallMesh
	{
		TArray<FVector> Positions;
		TArray<FVector> Normals;
		TArray<FVector2D> UV0, UV1, UV2;
		TArray<FColor> Colors;
		TArray<int32> Triangles;

		int32 Add(const FVector& P, const FVector& N, const FVector2D& A, const FVector2D& B, const FVector2D& C, const FColor& Color)
		{
			Normals.Add(N);
			UV0.Add(A);
			UV1.Add(B);
			UV2.Add(C);
			Colors.Add(Color);
			return Positions.Add(P);
		}

		/** A grid of Rows x Cols quads whose vertices were added row by row, `First` the first. */
		void Grid(int32 First, int32 Rows, int32 Cols)
		{
			for (int32 R = 0; R < Rows; ++R)
			{
				for (int32 C = 0; C < Cols; ++C)
				{
					const int32 I = First + R * (Cols + 1) + C;
					const int32 J = I + Cols + 1;
					Triangles.Append({I, J, I + 1, I + 1, J, J + 1});
				}
			}
		}

		void Upload(UProceduralMeshComponent* Mesh, UMaterialInterface* Material) const
		{
			Mesh->CreateMeshSection(0, Positions, Triangles, Normals, UV0, UV1, UV2, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>(), false);
			Mesh->SetMaterial(0, Material);
		}
	};
}

void UWaterfallSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UWaterfallSubsystem::Deinitialize()
{
	Reset();
	Super::Deinitialize();
}

bool UWaterfallSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWaterfallSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWaterfallSubsystem, STATGROUP_Tickables);
}

void UWaterfallSubsystem::Reset()
{
	if (Holder)
	{
		JoinedPictures::Leave(Holder, BuiltGeneration);  // stays to be seen from a joined tile
		Holder = nullptr;
	}
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	Feet.Reset();
	Stats = FWaterfallStats();
}

UProceduralMeshComponent* UWaterfallSubsystem::NewMesh(const FString& Name)
{
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Holder, *Name);
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->RegisterComponent();
	return Mesh;
}

void UWaterfallSubsystem::RebuildAll()
{
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || !GetWorld())
	{
		return;
	}
	Reset();
	const colony::Sim& Sim = *Source->GetSim();
	BuiltSim = &Sim;
	BuiltGeneration = Source->GetSimGeneration();
	BuiltOrigin = Source->GetWorldOrigin();
	const std::vector<colony::Waterfall>& Falls = Sim.map().waterfalls();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("WaterfallRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
	Holder->SetActorLabel(TEXT("Waterfalls"));
#endif
	UMaterialInterface* WaterMat = LoadObject<UMaterialInterface>(nullptr, WaterfallWaterPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* SheetMat = LoadObject<UMaterialInterface>(nullptr, WaterfallSheetPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* MistMat = LoadObject<UMaterialInterface>(nullptr, WaterfallMistPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	for (int32 I = 0; I < static_cast<int32>(Falls.size()); ++I)
	{
		BuildFall(Falls[static_cast<size_t>(I)], I, FWaterfallShape(), WaterMat, SheetMat, MistMat);
	}
	Stats.Falls = static_cast<int32>(Falls.size());
	// Off the floating rocks: thrown clear of the rock under the lip, and blown away before the ground.
	for (const colony::SkyWater& Water : Sim.map().skyRocks().falls())
	{
		colony::Waterfall Fall;
		Fall.x = Water.x;
		Fall.y = Water.y;
		Fall.nx = Water.nx;
		Fall.ny = Water.ny;
		Fall.topM = Water.z;
		Fall.bottomM = Water.z - Water.dropM;
		Fall.widthM = Water.widthM;
		Fall.path = Water.path;
		FWaterfallShape Shape;
		Shape.bToMist = true;
		Shape.StreamWidthM = Water.widthM * 1.7;  // its edges run into the banks
		// Fast enough to be past whatever stands out under the lip a third of the way down.
		Shape.LipSpeed = FMath::Max(1.6, 1.25 * Water.outM / FMath::Sqrt(2.0 * FMath::Max(4.0, Water.dropM * 0.35) / WaterfallGravity));
		BuildFall(Fall, Stats.Falls + Stats.SkyFalls, Shape, WaterMat, SheetMat, MistMat);
		++Stats.SkyFalls;
	}
	UE_LOG(LogWaterfall, Log, TEXT("Waterfalls: %d and %d off floating rocks (sheets %d, streams %d, mists %d, %lld triangles)%s"), Stats.Falls, Stats.SkyFalls, Stats.Sheets, Stats.Streams, Stats.Mists,
		Stats.Triangles, SheetMat ? TEXT("") : TEXT(" - M_Waterfall missing, run the WaterArt commandlet"));
}

void UWaterfallSubsystem::BuildFall(const colony::Waterfall& Fall, int32 Index, const FWaterfallShape& Shape, UMaterialInterface* WaterMat, UMaterialInterface* SheetMat, UMaterialInterface* MistMat)
{
	const FVector Out(Fall.nx, Fall.ny, 0.0);
	const FVector Across(-Fall.ny, Fall.nx, 0.0);
	const double Drop = FMath::Max(1.0, static_cast<double>(Fall.topM - Fall.bottomM));
	const double FallTime = FMath::Sqrt(2.0 * Drop / WaterfallGravity);
	const FVector Lip(Fall.x * 100.0, Fall.y * 100.0, Fall.topM * 100.0);
	const double Reach = WaterfallClearM + Shape.LipSpeed * FallTime;  // metres out at the bottom
	const FVector Foot = FVector(Fall.x * 100.0, Fall.y * 100.0, Fall.bottomM * 100.0) + Out * (Reach * 100.0);
	// Heard where it pours: at the foot, or at the lip of one that never lands.
	Feet.Add(Shape.bToMist ? Lip : Foot);

	// Where the bed turns steep for good the stream is white water: from there on it is drawn as the sheet's upper end.
	int32 Rapids = FMath::Max(0, static_cast<int32>(Fall.path.size()) - 1);
	while (Shape.bToMist && Rapids > 0)
	{
		const auto& Upper = Fall.path[static_cast<size_t>(Rapids - 1)];
		const auto& Lower = Fall.path[static_cast<size_t>(Rapids)];
		if (Upper[2] - Lower[2] <= 0.3f * FMath::Sqrt(FMath::Square(Upper[0] - Lower[0]) + FMath::Square(Upper[1] - Lower[1])))
		{
			break;
		}
		--Rapids;
	}

	// The stream over the rock: a ribbon along the path, a little over the rock, flowing down it.
	if (WaterMat && Rapids >= 1)
	{
		FFallMesh Stream;
		const int32 Points = Rapids + 1;
		for (int32 P = 0; P < Points; ++P)
		{
			const auto& A = Fall.path[static_cast<size_t>(FMath::Max(0, P - 1))];
			const auto& B = Fall.path[static_cast<size_t>(FMath::Min(Points - 1, P + 1))];
			FVector Dir(B[0] - A[0], B[1] - A[1], 0.0);
			Dir = Dir.GetSafeNormal(UE_SMALL_NUMBER, Out);
			const FVector Side(Dir.Y, -Dir.X, 0.0);  // so the ribbon faces up, wound as the terrain's ground is
			const auto& Here = Fall.path[static_cast<size_t>(P)];
			const FVector Middle(Here[0] * 100.0, Here[1] * 100.0, (Here[2] + 0.12) * 100.0);
			const FVector2D Flow(Dir.X * 1.6, Dir.Y * 1.6);
			for (int32 S = 0; S <= 1; ++S)
			{
				const double U = S == 0 ? -0.5 : 0.5;
				const FVector Pos = Middle + Side * (U * Shape.StreamWidthM * 100.0);
				Stream.Add(Pos, FVector::UpVector, FVector2D(Pos.X * 0.01, Pos.Y * 0.01), Flow, FVector2D(0.25, 0.0), FColor::White);
			}
		}
		Stream.Grid(0, Points - 1, 1);
		Stream.Upload(NewMesh(FString::Printf(TEXT("WaterfallStream%d"), Index)), WaterMat);
		Stats.Streams += 1;
		Stats.Triangles += Stream.Triangles.Num() / 3;
	}

	// The falling sheet: the free-fall curve from the lip to the pool, two layers (a dense core and a looser veil).
	if (SheetMat)
	{
		FFallMesh Sheet;
		for (int32 Layer = 0; Layer < 2; ++Layer)
		{
			const int32 First = Sheet.Positions.Num();
			const double Spread = Layer == 0 ? 1.0 : 1.25;
			const double Lift = Layer == 0 ? 0.0 : 0.08;
			const uint8 Density = Layer == 0 ? 255 : 120;
			double Along = 0.0;
			int32 BedRows = 0;
			for (int32 P = Rapids; P + 1 < static_cast<int32>(Fall.path.size()); ++P)
			{
				const auto& Here = Fall.path[static_cast<size_t>(P)];
				const auto& Next = Fall.path[static_cast<size_t>(P + 1)];
				const FVector From(Here[0], Here[1], Here[2]);
				const FVector Step = FVector(Next[0], Next[1], Next[2]) - From;
				const FVector Level = FVector(Step.X, Step.Y, 0.0).GetSafeNormal(UE_SMALL_NUMBER, Out);
				const FVector Side(-Level.Y, Level.X, 0.0);
				FVector Normal = FVector::CrossProduct(Side, Step.GetSafeNormal()).GetSafeNormal();
				Normal = Normal.Z < 0.0 ? -Normal : Normal;
				for (int32 C = 0; C <= WaterfallColumns; ++C)
				{
					const double U = static_cast<double>(C) / WaterfallColumns;
					const double Edge = FMath::Clamp(FMath::Min(U, 1.0 - U) / 0.18, 0.0, 1.0);
					const FVector Pos = From + Side * ((U - 0.5) * Fall.widthM * Spread) + Normal * (0.14 + Lift);
					Sheet.Add(Pos * 100.0, Normal, FVector2D((U - 0.5) * Fall.widthM * Spread, Along), FVector2D(3.0, static_cast<double>(Layer)), FVector2D(0.0, Drop),
						FColor(255, 255, 255, static_cast<uint8>(FMath::RoundToInt(Density * Edge))));
				}
				Along += Step.Size();
				++BedRows;
			}
			FVector Prev = Lip;
			for (int32 R = 0; R <= WaterfallRows; ++R)
			{
				// Rows closer together at the top, where the curve bends.
				const double S = static_cast<double>(R) / WaterfallRows;
				const double T = FallTime * S;
				const double OutM = WaterfallClearM + Lift + Shape.LipSpeed * T;
				const double DownM = 0.5 * WaterfallGravity * T * T;
				const FVector Centre = Lip + Out * (OutM * 100.0) - FVector(0.0, 0.0, DownM * 100.0);
				Along += (Centre - Prev).Size() * 0.01;
				Prev = Centre;
				const double Width = Fall.widthM * Spread * (1.0 + (Shape.bToMist ? 1.6 * S * S : 0.35 * S));
				// Facing out and a little up: the curve's normal.
				const FVector Tangent = (Out * Shape.LipSpeed - FVector(0.0, 0.0, WaterfallGravity * T)).GetSafeNormal();
				const FVector Normal = FVector::CrossProduct(Across, Tangent).GetSafeNormal();
				const double Speed = FMath::Sqrt(Shape.LipSpeed * Shape.LipSpeed + FMath::Square(WaterfallGravity * T));
				// Fades in at the lip's edges, out where it meets the pool.
				// Into the air: thinner from halfway down, gone at the end.
				const double Bottom = Shape.bToMist ? 1.0 - FMath::SmoothStep(0.55, 1.0, S) : FMath::Clamp((1.0 - S) / 0.06, 0.0, 1.0);
				for (int32 C = 0; C <= WaterfallColumns; ++C)
				{
					const double U = static_cast<double>(C) / WaterfallColumns;
					const double Edge = FMath::Clamp(FMath::Min(U, 1.0 - U) / 0.18, 0.0, 1.0);
					const FVector Pos = Centre + Across * ((U - 0.5) * Width * 100.0);
					const uint8 A = static_cast<uint8>(FMath::RoundToInt(Density * Edge * Bottom));
					Sheet.Add(Pos, FVector::DotProduct(Normal, Out) < 0.0 ? -Normal : Normal, FVector2D((U - 0.5) * Width, Along),
						FVector2D(Speed, static_cast<double>(Layer)), FVector2D(S, Drop), FColor(255, 255, 255, A));
				}
			}
			Sheet.Grid(First, BedRows + WaterfallRows, WaterfallColumns);
		}
		Sheet.Upload(NewMesh(FString::Printf(TEXT("WaterfallSheet%d"), Index)), SheetMat);
		Stats.Sheets += 1;
		Stats.Triangles += Sheet.Triangles.Num() / 3;
	}

	// Spray at the foot: four soft quads crossing at the foot and one lying on the water.
	if (MistMat)
	{
		FFallMesh Mist;
		const double Radius = (2.0 + Fall.widthM * (Shape.bToMist ? 1.6 : 0.6) + Drop * 0.05) * 100.0;
		const double Height = (2.5 + Drop * (Shape.bToMist ? 0.5 : 0.12)) * 100.0;
		for (int32 Q = 0; Q < 4; ++Q)
		{
			const double Angle = Q * PI / 4.0;
			const FVector Dir = Across * FMath::Cos(Angle) + Out * FMath::Sin(Angle);
			const FVector N = FVector::CrossProduct(Dir, FVector::UpVector).GetSafeNormal();
			const int32 First = Mist.Positions.Num();
			for (int32 Row = 0; Row <= 1; ++Row)
			{
				for (int32 C = 0; C <= 1; ++C)
				{
					const FVector Pos = Foot + Dir * ((C * 2.0 - 1.0) * Radius) + FVector(0.0, 0.0, Row * Height - 30.0);
					Mist.Add(Pos, N, FVector2D(C, 1.0 - Row), FVector2D(static_cast<double>(Q), 0.0), FVector2D(0.0, Drop), FColor::White);
				}
			}
			Mist.Grid(First, 1, 1);
		}
		// The one lying on the pool, where there is one.
		const int32 First = Mist.Positions.Num();
		for (int32 Row = 0; Row <= 1 && !Shape.bToMist; ++Row)
		{
			for (int32 C = 0; C <= 1; ++C)
			{
				const FVector Pos = Foot + Across * ((C * 2.0 - 1.0) * Radius * 1.3) + Out * ((Row * 2.0 - 1.0) * Radius * 1.3) + FVector(0.0, 0.0, 15.0);
				Mist.Add(Pos, FVector::UpVector, FVector2D(C, Row), FVector2D(4.0, 0.0), FVector2D(1.0, Drop), FColor::White);
			}
		}
		if (!Shape.bToMist)
		{
			Mist.Grid(First, 1, 1);
		}
		Mist.Upload(NewMesh(FString::Printf(TEXT("WaterfallMist%d"), Index)), MistMat);
		Stats.Mists += 1;
		Stats.Triangles += Mist.Triangles.Num() / 3;
	}
}

void UWaterfallSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || GWaterfallsEnable.GetValueOnGameThread() == 0)
	{
		if (Holder)
		{
			Reset();
		}
		return;
	}
	const colony::Sim& Sim = *Source->GetSim();
	if (!Holder || BuiltGeneration != Source->GetSimGeneration() || BuiltSim != &Sim)
	{
		RebuildAll();
		return;
	}
	if (Source->GetWorldOrigin() != BuiltOrigin)
	{
		BuiltOrigin = Source->GetWorldOrigin();
		Holder->SetActorLocation(BuiltOrigin);
	}
	// The roar at each foot while the camera is in range.
	Stats.HeldSounds = 0;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (!PC || !PC->PlayerCameraManager || !Sound)
	{
		return;
	}
	const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
	for (int32 I = 0; I < Feet.Num(); ++I)
	{
		const FVector At = BuiltOrigin + Feet[I];
		if (FVector::Dist(At, Camera) < WaterfallSoundRangeM * 100.0)
		{
			Sound->HoldLoop(TEXT("Amb_Waterfall"), 0x57460000ull + static_cast<uint64>(I), At);
			++Stats.HeldSounds;
		}
	}
}
