#include "PitchedRoofSubsystem.h"

#include "Components/SceneComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ProceduralMeshComponent.h"

#include "LevelsSubsystem.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"
#include "TerrainSubsystem.h"
#include "WetnessShared.h"

#include "ColonySim/Map.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

namespace
{
	TAutoConsoleVariable<int32> GPitchedRoofsEnable(
		TEXT("PitchedRoofs.Enable"), 1, TEXT("1 draws slanted roofs (wood shingles, terracotta tiles), 0 draws none."), ECVF_Default);

	const TCHAR* const PrPbrPath = TEXT("/Game/Rim3D/Generated/Guns/M_GunPBR.M_GunPBR");

	// sRGB fallbacks when the textured material is missing: shingles, tiles, timber.
	const FColor PrColors[3] = {FColor(122, 88, 58), FColor(176, 84, 52), FColor(110, 80, 52)};

	constexpr double PrTileThicknessM = 0.08;
	constexpr double PrEaveM = 0.35;
	constexpr double PrTextureM = 1.5;   // one texture repeat on the roof, metres
	constexpr double PrTimberM = 1.0;    // one repeat of the timber
	constexpr double PrRafterW = 0.08;
	constexpr double PrRafterH = 0.14;

	struct FPrMesh
	{
		TArray<FVector> Positions;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		TArray<FColor> Colors;
		TArray<int32> Triangles;
		FColor Color = FColor::White;

		void Tri(const FVector& A, FVector B, FVector C, FVector2D UA, FVector2D UB, FVector2D UC, const FVector& Facing)
		{
			FVector Normal = FVector::CrossProduct(C - A, B - A);
			if (Normal.IsNearlyZero(1.0e-6))
			{
				return;
			}
			if (FVector::DotProduct(Normal, Facing) < 0.0)
			{
				Swap(B, C);
				Swap(UB, UC);
				Normal = -Normal;
			}
			Normal.Normalize();
			const FColor Linear = FLinearColor::FromSRGBColor(Color).ToFColor(false);
			const int32 First = Positions.Num();
			Positions.Append({A, B, C});
			Normals.Append({Normal, Normal, Normal});
			UVs.Append({UA, UB, UC});
			Colors.Append({Linear, Linear, Linear});
			Triangles.Append({First, First + 1, First + 2});
		}

		void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector2D& UA, const FVector2D& UB,
			const FVector2D& UC, const FVector2D& UD, const FVector& Facing)
		{
			Tri(A, B, C, UA, UB, UC, Facing);
			Tri(A, C, D, UA, UC, UD, Facing);
		}

		/** A quad with the timber's planar mapping (by world position, cm). */
		void Plank(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Facing)
		{
			const auto Map = [&Facing](const FVector& P)
			{
				const double S = 0.01 / PrTimberM;
				if (FMath::Abs(Facing.Z) > 0.7)
				{
					return FVector2D(P.X * S, P.Y * S);
				}
				return FMath::Abs(Facing.X) > FMath::Abs(Facing.Y) ? FVector2D(P.Y * S, P.Z * S) : FVector2D(P.X * S, P.Z * S);
			};
			Quad(A, B, C, D, Map(A), Map(B), Map(C), Map(D), Facing);
		}

		/** A beam between two points (cm), `Width` wide and `Height` tall below the line, with its bottom and sides. */
		void Beam(const FVector& From, const FVector& To, double Width, double Height)
		{
			FVector Along = To - From;
			if (Along.IsNearlyZero())
			{
				return;
			}
			Along.Normalize();
			FVector Side = FVector::CrossProduct(Along, FVector::UpVector);
			if (Side.IsNearlyZero())
			{
				Side = FVector(1.0, 0.0, 0.0);
			}
			Side.Normalize();
			const FVector Down = FVector::CrossProduct(Side, Along).GetSafeNormal() * -1.0;
			const FVector S = Side * (Width * 0.5);
			const FVector H = Down * Height;
			Plank(From - S, To - S, To - S + H, From - S + H, -Side);
			Plank(From + S, To + S, To + S + H, From + S + H, Side);
			Plank(From - S + H, To - S + H, To + S + H, From + S + H, Down);
			Plank(From - S, To - S, To + S, From + S, -Down);
		}
	};

	void PrApply(UProceduralMeshComponent* Mesh, int32 Section, const FPrMesh& Data, UMaterialInterface* Material)
	{
		if (Data.Positions.IsEmpty())
		{
			Mesh->ClearMeshSection(Section);
			return;
		}
		Mesh->CreateMeshSection(Section, Data.Positions, Data.Triangles, Data.Normals, Data.UVs, Data.Colors, TArray<FProcMeshTangent>(), false);
		if (Material)
		{
			Mesh->SetMaterial(Section, Material);
		}
	}

	/** A PNG from assets/textures/roofs as a texture with its whole mip chain (box filtered), or null. */
	UTexture2D* PrLoadTexture(const FString& Name)
	{
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/textures/roofs") / (Name + TEXT(".png")));
		TArray<uint8> Compressed;
		if (!FFileHelper::LoadFileToArray(Compressed, *File, FILEREAD_Silent))
		{
			UE_LOG(LogTemp, Warning, TEXT("Pitched roofs: %s is missing; plain colours"), *File);
			return nullptr;
		}
		IImageWrapperModule& Wrappers = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName(TEXT("ImageWrapper")));
		const TSharedPtr<IImageWrapper> Png = Wrappers.CreateImageWrapper(EImageFormat::PNG);
		TArray64<uint8> Decoded;
		if (!Png.IsValid() || !Png->SetCompressed(Compressed.GetData(), Compressed.Num()) || !Png->GetRaw(ERGBFormat::BGRA, 8, Decoded))
		{
			return nullptr;
		}
		int32 Width = static_cast<int32>(Png->GetWidth());
		int32 Height = static_cast<int32>(Png->GetHeight());
		if (Width < 4 || Height < 4 || Decoded.Num() < static_cast<int64>(Width) * Height * 4)
		{
			return nullptr;
		}
		UTexture2D* Texture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
		FTexturePlatformData* Platform = Texture ? Texture->GetPlatformData() : nullptr;
		if (!Platform || Platform->Mips.Num() == 0)
		{
			return nullptr;
		}
		TArray64<uint8> Level = MoveTemp(Decoded);
		for (int32 Index = 0; Width >= 1 && Height >= 1; ++Index)
		{
			FTexture2DMipMap* Mip = Index == 0 ? &Platform->Mips[0] : new FTexture2DMipMap(Width, Height, 1);
			if (Index > 0)
			{
				Platform->Mips.Add(Mip);
			}
			void* Data = Mip->BulkData.Lock(LOCK_READ_WRITE);
			const int64 Bytes = static_cast<int64>(Width) * Height * 4;
			if (Index > 0)
			{
				Data = Mip->BulkData.Realloc(Bytes);
			}
			FMemory::Memcpy(Data, Level.GetData(), FMath::Min<int64>(Bytes, Mip->BulkData.GetBulkDataSize()));
			Mip->BulkData.Unlock();
			if (Width == 1 || Height == 1)
			{
				break;
			}
			// The next level: each pixel the mean of four.
			const int32 NextW = Width / 2;
			const int32 NextH = Height / 2;
			TArray64<uint8> Next;
			Next.SetNumUninitialized(static_cast<int64>(NextW) * NextH * 4);
			for (int32 Y = 0; Y < NextH; ++Y)
			{
				for (int32 X = 0; X < NextW; ++X)
				{
					for (int32 C = 0; C < 4; ++C)
					{
						const auto At = [&](int32 SX, int32 SY) { return static_cast<int32>(Level[(static_cast<int64>(SY) * Width + SX) * 4 + C]); };
						const int32 Sum = At(2 * X, 2 * Y) + At(2 * X + 1, 2 * Y) + At(2 * X, 2 * Y + 1) + At(2 * X + 1, 2 * Y + 1);
						Next[(static_cast<int64>(Y) * NextW + X) * 4 + C] = static_cast<uint8>((Sum + 2) / 4);
					}
				}
			}
			Level = MoveTemp(Next);
			Width = NextW;
			Height = NextH;
		}
		Texture->SRGB = true;
		Texture->Filter = TF_Default;
		Texture->AddressX = TA_Wrap;
		Texture->AddressY = TA_Wrap;
		Texture->NeverStream = true;
		Texture->UpdateResource();
		return Texture;
	}

	bool PrStony(const colony::Sim& Sim, colony::DefId Stuff)
	{
		if (!Stuff.valid())
		{
			return false;
		}
		const colony::Def& Def = Sim.defs().get(Stuff);
		for (size_t I = 0; I < Def.count("stuffProps.categories"); ++I)
		{
			if (Def.textAt("stuffProps.categories", I) == "Stony")
			{
				return true;
			}
		}
		return false;
	}

	/** One roof's meshes, tile by tile (cm; x and y as the roof's own cells). `Built` says which of its tiles stand, `Stony`
	 *  which are terracotta, `HeightAt` how high its ceiling is, metres. Returns the tiles drawn. */
	int32 PrBuildRoof(const colony::PitchedRoof& Roof, const colony::PitchedRoofs& Roofs, TFunctionRef<bool(const colony::CellPos&)> Built,
		TFunctionRef<bool(const colony::CellPos&)> Stony, TFunctionRef<double(double, double)> HeightAt, FPrMesh (&Tops)[2], FPrMesh& Frame)
	{
		const colony::CellRect& R = Roof.rect;
		int32 Tiles = 0;
		for (int32 Y = R.minY; Y < R.minY + R.sizeY; ++Y)
		{
			for (int32 X = R.minX; X < R.minX + R.sizeX; ++X)
			{
				const colony::CellPos Cell{X, Y, R.level};
				if (!Built(Cell))
				{
					continue;
				}
				const colony::PitchedRoofShape S = Roofs.shapeOf(Roof, Cell);
				if (!S.valid)
				{
					continue;
				}
				++Tiles;
				FPrMesh& Top = Tops[Stony(Cell) ? 1 : 0];
				// u runs along the slope, v along the ridge, both 0 to 1 over the cell; h metres over the ceiling's top.
				const auto P = [&](double U, double V, double H)
				{
					const double WX = S.slopeAlongX ? X + U : X + V;
					const double WY = S.slopeAlongX ? Y + V : Y + U;
					const double Base = HeightAt(WX, WY);
					return FVector(WX * 100.0, WY * 100.0, (Base + H) * 100.0 + 2.0);
				};
				const double SlopeWorld0 = S.slopeAlongX ? X : Y;
				const double RidgeWorld0 = S.slopeAlongX ? Y : X;
				// The slope as a list of points across the cell: two, or three with the ridge in the middle.
				TArray<FVector2D, TInlineAllocator<3>> Profile;  // (u, h)
				Profile.Add(FVector2D(0.0, S.h0));
				if (S.peak)
				{
					Profile.Add(FVector2D(0.5, S.rise));
				}
				Profile.Add(FVector2D(1.0, S.h1));
				// Eaves: a low edge of the roof hangs out past the wall.
				const colony::CellPos Before = S.slopeAlongX ? colony::CellPos{X - 1, Y, R.level} : colony::CellPos{X, Y - 1, R.level};
				const colony::CellPos After = S.slopeAlongX ? colony::CellPos{X + 1, Y, R.level} : colony::CellPos{X, Y + 1, R.level};
				if (!Roof.wants(Before) && Profile[1].Y > Profile[0].Y)
				{
					const double G = (Profile[1].Y - Profile[0].Y) / (Profile[1].X - Profile[0].X);
					Profile.Insert(FVector2D(-PrEaveM, Profile[0].Y - G * PrEaveM), 0);
				}
				if (!Roof.wants(After) && Profile[Profile.Num() - 2].Y > Profile.Last().Y)
				{
					const FVector2D A = Profile[Profile.Num() - 2];
					const FVector2D B = Profile.Last();
					const double G = (B.Y - A.Y) / (B.X - A.X);
					Profile.Add(FVector2D(1.0 + PrEaveM, B.Y + G * PrEaveM));
				}
				for (int32 K = 0; K + 1 < Profile.Num(); ++K)
				{
					const FVector2D A = Profile[K];
					const FVector2D B = Profile[K + 1];
					const double Run = B.X - A.X;
					const double Stretch = FMath::Sqrt(1.0 + FMath::Square((B.Y - A.Y) / Run));
					const double VA = (SlopeWorld0 + A.X) * Stretch / PrTextureM;
					const double VB = (SlopeWorld0 + B.X) * Stretch / PrTextureM;
					const double U0 = RidgeWorld0 / PrTextureM;
					const double U1 = (RidgeWorld0 + 1.0) / PrTextureM;
					const FVector Facing(0.0, 0.0, 1.0);
					Top.Quad(P(A.X, 0.0, A.Y + PrTileThicknessM), P(B.X, 0.0, B.Y + PrTileThicknessM), P(B.X, 1.0, B.Y + PrTileThicknessM),
						P(A.X, 1.0, A.Y + PrTileThicknessM), FVector2D(U0, VA), FVector2D(U0, VB), FVector2D(U1, VB), FVector2D(U1, VA), Facing);
					Frame.Plank(P(A.X, 0.0, A.Y), P(B.X, 0.0, B.Y), P(B.X, 1.0, B.Y), P(A.X, 1.0, A.Y), FVector(0.0, 0.0, -1.0));
					// Where the next tile along the ridge is missing (a gable end or a hole): the tiles' cut edge.
					for (int32 Side = 0; Side < 2; ++Side)
					{
						const colony::CellPos N = S.slopeAlongX ? colony::CellPos{X, Y + (Side == 0 ? -1 : 1), R.level}
																: colony::CellPos{X + (Side == 0 ? -1 : 1), Y, R.level};
						if (!Built(N))
						{
							const double V = Side == 0 ? 0.0 : 1.0;
							const FVector Out = S.slopeAlongX ? FVector(0.0, Side == 0 ? -1.0 : 1.0, 0.0) : FVector(Side == 0 ? -1.0 : 1.0, 0.0, 0.0);
							Frame.Plank(P(A.X, V, A.Y), P(B.X, V, B.Y), P(B.X, V, B.Y + PrTileThicknessM), P(A.X, V, A.Y + PrTileThicknessM), Out);
						}
					}
				}
				// Holes along the slope: the cut edge where the next tile up or down the slope is gone.
				for (int32 Side = 0; Side < 2; ++Side)
				{
					const colony::CellPos N = Side == 0 ? Before : After;
					if (Roof.wants(N) && !Built(N))
					{
						const double U = Side == 0 ? 0.0 : 1.0;
						const double H = Side == 0 ? S.h0 : S.h1;
						const FVector Out = S.slopeAlongX ? FVector(Side == 0 ? -1.0 : 1.0, 0.0, 0.0) : FVector(0.0, Side == 0 ? -1.0 : 1.0, 0.0);
						Frame.Plank(P(U, 0.0, H), P(U, 1.0, H), P(U, 1.0, H + PrTileThicknessM), P(U, 0.0, H + PrTileThicknessM), Out);
					}
				}
				// Gables: boards close the roof's ends from the ceiling up to the slope.
				for (int32 Side = 0; Side < 2; ++Side)
				{
					if (!(Side == 0 ? S.gableLow : S.gableHigh))
					{
						continue;
					}
					const double V = Side == 0 ? 0.0 : 1.0;
					const FVector Out = S.slopeAlongX ? FVector(0.0, Side == 0 ? -1.0 : 1.0, 0.0) : FVector(Side == 0 ? -1.0 : 1.0, 0.0, 0.0);
					if (S.peak)
					{
						Frame.Plank(P(0.0, V, 0.0), P(0.5, V, 0.0), P(0.5, V, S.rise), P(0.0, V, S.h0), Out);
						Frame.Plank(P(0.5, V, 0.0), P(1.0, V, 0.0), P(1.0, V, S.h1), P(0.5, V, S.rise), Out);
					}
					else
					{
						Frame.Plank(P(0.0, V, 0.0), P(1.0, V, 0.0), P(1.0, V, S.h1), P(0.0, V, S.h0), Out);
					}
				}
				// Trusses every 2 m along the ridge: a rafter under the slope and a tie beam across the ceiling, and a king post
				// under the ridge.
				const int32 Along = S.slopeAlongX ? Y - R.minY : X - R.minX;
				if (Along % 2 == 0)
				{
					for (int32 K = 0; K + 1 < Profile.Num(); ++K)
					{
						const FVector2D A = Profile[K];
						const FVector2D B = Profile[K + 1];
						Frame.Beam(P(FMath::Max(A.X, 0.0), 0.5, FMath::Max(0.0, A.Y)), P(FMath::Min(B.X, 1.0), 0.5, FMath::Max(0.0, B.Y)), PrRafterW * 100.0, PrRafterH * 100.0);
					}
					Frame.Beam(P(0.0, 0.5, PrRafterH), P(1.0, 0.5, PrRafterH), PrRafterW * 100.0, PrRafterH * 100.0);
					const bool bRidgeMid = S.peak;
					const bool bRidgeEdge = !S.peak && S.h1 > S.h0 && FMath::IsNearlyEqual(S.h1, S.rise, 0.01f) && S.style == colony::RoofStyle::Gable;
					if (bRidgeMid || bRidgeEdge)
					{
						const double U = bRidgeMid ? 0.5 : 1.0;
						Frame.Beam(P(U, 0.5, S.rise), P(U, 0.5, PrRafterH), PrRafterW * 100.0, PrRafterW * 100.0);
					}
				}
				// The ridge cap over the top of a gable.
				if (S.style == colony::RoofStyle::Gable && (S.peak || (S.h1 > S.h0 && FMath::IsNearlyEqual(S.h1, S.rise, 0.01f))))
				{
					const double U = S.peak ? 0.5 : 1.0;
					const double H = S.rise + PrTileThicknessM;
					const double W = 0.12;
					Top.Quad(P(U - W, 0.0, H), P(U, 0.0, H + 0.06), P(U, 1.0, H + 0.06), P(U - W, 1.0, H), FVector2D(0.0, 0.0), FVector2D(0.0, 0.08),
						FVector2D(0.66, 0.08), FVector2D(0.66, 0.0), FVector(0.0, 0.0, 1.0));
					if (S.peak)
					{
						Top.Quad(P(U, 0.0, H + 0.06), P(U + W, 0.0, H), P(U + W, 1.0, H), P(U, 1.0, H + 0.06), FVector2D(0.0, 0.08), FVector2D(0.0, 0.0),
							FVector2D(0.66, 0.0), FVector2D(0.66, 0.08), FVector(0.0, 0.0, 1.0));
					}
				}
			}
		}
		return Tiles;
	}
}

bool UPitchedRoofSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPitchedRoofSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPitchedRoofSubsystem, STATGROUP_Tickables);
}

void UPitchedRoofSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UPitchedRoofSubsystem::Deinitialize()
{
	Teardown();
	Super::Deinitialize();
}

void UPitchedRoofSubsystem::Teardown()
{
	if (DrawActor)
	{
		DrawActor->Destroy();
	}
	DrawActor = nullptr;
	Meshes.Reset();
	MeshLevels.Reset();
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	Signature = ~0ULL;
	ShownTop = -2;
	TilesDrawn = 0;
}

void UPitchedRoofSubsystem::LoadMaterials()
{
	if (Materials.Num() == 3)
	{
		return;
	}
	Materials.Reset();
	Textures.Reset();
	UMaterialInterface* Pbr = LoadObject<UMaterialInterface>(nullptr, PrPbrPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Plain = WetnessShared::LoadSolidMaterial();
	const TCHAR* const Names[3] = {TEXT("roof_wood"), TEXT("roof_terracotta"), TEXT("roof_timber")};
	bTextured = Pbr != nullptr;
	for (int32 I = 0; I < 3; ++I)
	{
		UTexture2D* Texture = Pbr ? PrLoadTexture(Names[I]) : nullptr;
		UMaterialInstanceDynamic* Surface = Texture ? UMaterialInstanceDynamic::Create(Pbr, this) : nullptr;
		if (Surface)
		{
			Surface->SetTextureParameterValue(TEXT("BaseColorMap"), Texture);
			Surface->SetScalarParameterValue(TEXT("RoughnessScale"), I == 1 ? 0.75f : 0.9f);
			Textures.Add(Texture);
			Materials.Add(Surface);
		}
		else
		{
			bTextured = false;
			Materials.Add(Plain);
		}
	}
}

bool UPitchedRoofSubsystem::WantRoofs() const
{
	if (const UTerrainSubsystem* Terrain = GetWorld() ? GetWorld()->GetSubsystem<UTerrainSubsystem>() : nullptr; Terrain && Terrain->IsBuilt())
	{
		return Terrain->AreRoofsShown();
	}
	const UOverseerSubsystem* Overseer = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	return !(Overseer && Overseer->IsOverseerCamera()) || Overseer->AreRoofsShown();
}

void UPitchedRoofSubsystem::Rebuild()
{
	USimSubsystem* Sim = Bridge.Get();
	const colony::Sim& Core = *Sim->GetSim();
	const colony::Map& Map = Core.map();
	const colony::PitchedRoofs& Roofs = Core.pitchedRoofs();
	const entt::registry& Reg = Core.things().registry();
	++Rebuilds;
	LoadMaterials();
	if (!DrawActor)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		BuiltOrigin = Sim->GetWorldOrigin();
		DrawActor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
		USceneComponent* Root = NewObject<USceneComponent>(DrawActor, TEXT("PitchedRoofsRoot"));
		DrawActor->SetRootComponent(Root);
		Root->RegisterComponent();
		Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
		DrawActor->SetActorLabel(TEXT("PitchedRoofs"));
#endif
	}
	TilesDrawn = 0;
	int32 Used = 0;
	for (const colony::PitchedRoof& Roof : Roofs.roofs())
	{
		const colony::CellRect& R = Roof.rect;
		FPrMesh Tops[2];   // wood shingles, terracotta
		FPrMesh Frame;     // timber: undersides, edges, gables, trusses
		Tops[0].Color = PrColors[0];
		Tops[1].Color = PrColors[1];
		Frame.Color = PrColors[2];
		const auto TileAt = [&](const colony::CellPos& C) -> colony::Entity
		{
			if (!Map.inBounds(C))
			{
				return colony::kNoEntity;
			}
			const colony::Entity Tile = Map.buildingAt(C);
			return Tile != colony::kNoEntity && Roofs.isRoofTile(Reg.get<colony::Thing>(Tile).def) ? Tile : colony::kNoEntity;
		};
		const int32 Tiles = PrBuildRoof(
			Roof, Roofs, [&](const colony::CellPos& C) { return TileAt(C) != colony::kNoEntity; },
			[&](const colony::CellPos& C)
			{
				const colony::ThingView* View = Sim->GetCurrentSnapshot().find(TileAt(C));
				return View && PrStony(Core, View->stuff);
			},
			[&](double WX, double WY)
			{
				return static_cast<double>(Map.heightAt(static_cast<float>(FMath::Clamp(WX, 0.0, Map.width() - 0.001)),
					static_cast<float>(FMath::Clamp(WY, 0.0, Map.height() - 0.001)), R.level));
			},
			Tops, Frame);
		// For an even width the far side of the ridge cap is the next cell's: it shares the line, so the cap's near half is enough.
		if (Tiles == 0)
		{
			continue;
		}
		TilesDrawn += Tiles;
		UProceduralMeshComponent* Mesh = Used < Meshes.Num() ? Meshes[Used].Get() : nullptr;
		if (!Mesh)
		{
			Mesh = NewObject<UProceduralMeshComponent>(DrawActor);
			Mesh->bUseAsyncCooking = false;
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->bAffectDistanceFieldLighting = false;
			Mesh->SetupAttachment(DrawActor->GetRootComponent());
			Mesh->RegisterComponent();
			Meshes.Add(Mesh);
			MeshLevels.Add(0);
		}
		PrApply(Mesh, 0, Tops[0], Materials[0]);
		PrApply(Mesh, 1, Tops[1], Materials[1]);
		PrApply(Mesh, 2, Frame, Materials[2]);
		MeshLevels[Used] = R.level;
		++Used;
	}
	// Meshes of roofs that are gone.
	for (int32 I = Meshes.Num() - 1; I >= Used; --I)
	{
		if (Meshes[I])
		{
			Meshes[I]->DestroyComponent();
		}
		Meshes.RemoveAt(I);
		MeshLevels.RemoveAt(I);
	}
	ApplyVisibility(true);
}

UProceduralMeshComponent* UPitchedRoofSubsystem::BuildInAir(AActor& Actor, const colony::PitchedRoof& Roof, const TMap<FIntPoint, colony::DefId>& Tiles)
{
	const USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim() || GPitchedRoofsEnable.GetValueOnGameThread() == 0)
	{
		return nullptr;
	}
	LoadMaterials();
	const colony::Sim& Core = *Sim->GetSim();
	FPrMesh Tops[2];
	FPrMesh Frame;
	Tops[0].Color = PrColors[0];
	Tops[1].Color = PrColors[1];
	Frame.Color = PrColors[2];
	const double Ceiling = static_cast<double>(Roof.rect.level) * colony::Map::kLevelHeightM;
	const int32 Count = PrBuildRoof(
		Roof, Core.pitchedRoofs(), [&Tiles](const colony::CellPos& C) { return Tiles.Contains(FIntPoint(C.x, C.y)); },
		[&Tiles, &Core](const colony::CellPos& C)
		{
			const colony::DefId* Stuff = Tiles.Find(FIntPoint(C.x, C.y));
			return Stuff && PrStony(Core, *Stuff);
		},
		[Ceiling](double, double) { return Ceiling; }, Tops, Frame);
	if (Count == 0)
	{
		return nullptr;
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(&Actor);
	Mesh->bUseAsyncCooking = false;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetupAttachment(Actor.GetRootComponent());
	Mesh->RegisterComponent();
	PrApply(Mesh, 0, Tops[0], Materials[0]);
	PrApply(Mesh, 1, Tops[1], Materials[1]);
	PrApply(Mesh, 2, Frame, Materials[2]);
	return Mesh;
}

void UPitchedRoofSubsystem::ApplyVisibility(bool bForce)
{
	const int32 Top = ULevelsSubsystem::TopShownLevel(GetWorld());
	const bool bRoofs = WantRoofs();
	if (!bForce && Top == ShownTop && bRoofs == bRoofsShown)
	{
		return;
	}
	ShownTop = Top;
	bRoofsShown = bRoofs;
	for (int32 I = 0; I < Meshes.Num(); ++I)
	{
		if (Meshes[I])
		{
			// The roof stands on a ceiling of its level and rises into the one above: shown with that level's floors.
			Meshes[I]->SetVisibility(bRoofs && MeshLevels[I] <= Top);
		}
	}
}

void UPitchedRoofSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim() || GPitchedRoofsEnable.GetValueOnGameThread() == 0 || !GetWorld())
	{
		if (DrawActor)
		{
			Teardown();
		}
		return;
	}
	const colony::Sim& Core = *Sim->GetSim();
	if (BuiltSim != &Core || BuiltGeneration != Sim->GetSimGeneration())
	{
		Teardown();
		BuiltSim = &Core;
		BuiltGeneration = Sim->GetSimGeneration();
	}
	const uint64 Now = Core.pitchedRoofs().changes() * 1000003ULL + Core.map().buildingChanges() * 31ULL + Core.map().upperFloorChanges();
	if (Core.pitchedRoofs().roofs().empty() && Meshes.IsEmpty())
	{
		Signature = Now;
		return;
	}
	if (Now != Signature)
	{
		Signature = Now;
		Rebuild();
	}
	if (DrawActor && Sim->GetWorldOrigin() != BuiltOrigin)
	{
		BuiltOrigin = Sim->GetWorldOrigin();
		DrawActor->SetActorLocation(BuiltOrigin);
	}
	ApplyVisibility(false);
}
