#include "RoofLookSubsystem.h"

#include "Components/SceneComponent.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "WetnessShared.h"

namespace
{
	const TCHAR* const RoofLookPbrPath = TEXT("/Game/Rim3D/Generated/Guns/M_GunPBR.M_GunPBR");
	const TCHAR* const RoofLookMetalMaskPath = TEXT("/Game/Rim3D/Generated/Guns/T_GunMaskWhite.T_GunMaskWhite");
	// Trim is a few centimetres: past this it is less than a pixel or two.
	constexpr float RoofLookTrimCm = 9000.0f;

	// One repeat of the other roof sheets (assets/stuff_textures.json: roof_sheet_*).
	constexpr double RoofLookSheetMetres = 2.0;

	struct FRoofLookSlot
	{
		const TCHAR* Surface;
		double Metres;     // one repeat of the picture; 0: the shape's u and v are repeats already
		float Roughness;
		bool bMetal;
		FColor Plain;      // sRGB, without the scans
	};

	// In RoofSlot's order.
	const FRoofLookSlot RoofLookSlots[colony::kRoofSlots] = {
		{TEXT("roof_shingles"), 0.0, 1.0f, false, FColor(122, 88, 58)},
		{TEXT("roof_tiles"), 0.0, 0.9f, false, FColor(176, 84, 52)},
		{TEXT("roof_timber"), 1.4, 1.0f, false, FColor(110, 80, 52)},
		{TEXT("wood"), 2.0, 1.0f, false, FColor(140, 104, 68)},
		{TEXT("roof_sheet"), 2.5, 1.0f, true, FColor(140, 142, 144)},
		{nullptr, 2.0, 1.0f, false, FColor(140, 104, 68)},
		{TEXT("roof_metal"), 1.0, 1.0f, true, FColor(96, 98, 100)},
	};
}

UMaterialInterface* URoofLookSubsystem::MakeSurface(const FString& Surface, float Roughness, bool bMetal)
{
	UMaterialInterface* Pbr = LoadObject<UMaterialInterface>(nullptr, RoofLookPbrPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UTexture2D* MetalMask = LoadObject<UTexture2D>(nullptr, RoofLookMetalMaskPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	const TCHAR* const Kinds[3] = {TEXT("color"), TEXT("normal"), TEXT("rough")};
	UTexture2D* Maps[3] = {nullptr, nullptr, nullptr};
	for (int32 K = 0; K < 3; ++K)
	{
		const FString Name = FString::Printf(TEXT("T_%s_%s"), *Surface, Kinds[K]);
		Maps[K] = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Surfaces/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	UMaterialInstanceDynamic* Made = Pbr && Maps[0] && Maps[1] && Maps[2] ? UMaterialInstanceDynamic::Create(Pbr, this) : nullptr;
	if (!Made)
	{
		UE_LOG(LogTemp, Warning, TEXT("Roofs: the %s scans are missing (art steps stuff-textures, surface-materials); a plain colour"), *Surface);
		return nullptr;
	}
	Made->SetTextureParameterValue(TEXT("BaseColorMap"), Maps[0]);
	Made->SetTextureParameterValue(TEXT("NormalMap"), Maps[1]);
	Made->SetTextureParameterValue(TEXT("RoughnessMap"), Maps[2]);
	Made->SetScalarParameterValue(TEXT("RoughnessScale"), Roughness);
	if (bMetal && MetalMask)
	{
		Made->SetTextureParameterValue(TEXT("MetallicMap"), MetalMask);
		Textures.AddUnique(MetalMask);
	}
	for (UTexture2D* Map : Maps)
	{
		Textures.Add(Map);
	}
	return Made;
}

void URoofLookSubsystem::Load()
{
	if (Materials.Num() == colony::kRoofSlots)
	{
		return;
	}
	Materials.Reset();
	Textures.Reset();
	TexturedSlots = 0;
	UMaterialInterface* Plain = WetnessShared::LoadSolidMaterial();
	for (int32 I = 0; I < colony::kRoofSlots; ++I)
	{
		const FRoofLookSlot& Slot = RoofLookSlots[I];
		UMaterialInterface* Made = Slot.Surface ? MakeSurface(Slot.Surface, Slot.Roughness, Slot.bMetal) : nullptr;
		Materials.Add(Made ? Made : Plain);
		TexturedSlots |= Made ? 1u << I : 0u;
	}
}

UMaterialInterface* URoofLookSubsystem::GetMaterial(colony::RoofSlot Slot)
{
	Load();
	return Materials[static_cast<int32>(Slot)];
}

bool URoofLookSubsystem::IsTextured(colony::RoofSlot Slot)
{
	Load();
	return (TexturedSlots & (1u << static_cast<uint32>(Slot))) != 0;
}

UProceduralMeshComponent* URoofLookSubsystem::MakeMesh(AActor* Owner, bool bTrim)
{
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Owner);
	Mesh->bUseAsyncCooking = false;
	WetnessShared::MarkBasePiece(Mesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->bAffectDistanceFieldLighting = false;
	if (bTrim)
	{
		Mesh->SetCastShadow(false);
		Mesh->SetCullDistance(RoofLookTrimCm);
	}
	Mesh->SetupAttachment(Owner->GetRootComponent());
	Mesh->RegisterComponent();
	return Mesh;
}

int32 URoofLookSubsystem::Apply(UProceduralMeshComponent* Mesh, const std::array<colony::RoofSurface, colony::kRoofSlots>& Surfaces, UMaterialInterface* Wall,
	const FString& Sheet, double WallMetres)
{
	Load();
	UMaterialInterface* Other = nullptr;
	if (!Sheet.IsEmpty())
	{
		// Painted, rusty or dull sheet doesn't shine like new steel: no metal mask.
		const TObjectPtr<UMaterialInterface>* Found = Sheets.Find(Sheet);
		Other = Found ? Found->Get() : Sheets.Add(Sheet, MakeSurface(Sheet, 1.0f, false)).Get();
	}
	Mesh->ClearAllMeshSections();
	FMade* Known = Laid.FindByPredicate([Mesh](const FMade& One) { return One.Mesh.Get() == Mesh; });
	if (!Known)
	{
		Laid.RemoveAllSwap([](const FMade& One) { return !One.Mesh.IsValid(); });
		Known = &Laid.AddDefaulted_GetRef();
		Known->Mesh = Mesh;
	}
	++Known->Serial;
	int32 Section = 0;
	int32 Count = 0;
	for (int32 S = 0; S < colony::kRoofSlots; ++S)
	{
		const colony::RoofSurface& From = Surfaces[static_cast<size_t>(S)];
		if (From.indices.empty())
		{
			continue;
		}
		const bool bWall = S == static_cast<int32>(colony::RoofSlot::Wall);
		const int32 Used = bWall && !Wall ? static_cast<int32>(colony::RoofSlot::Boards) : S;
		UMaterialInterface* const Sheeted = S == static_cast<int32>(colony::RoofSlot::Sheet) ? Other : nullptr;
		const double Metres = Sheeted ? RoofLookSheetMetres : bWall && Wall && WallMetres > 0.0 ? WallMetres : RoofLookSlots[Used].Metres;
		const double Scale = Metres > 0.0 ? 1.0 / Metres : 1.0;
		const int32 Vertices = static_cast<int32>(From.vertices.size());
		TArray<FVector> Positions;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		TArray<FColor> Colors;
		TArray<FProcMeshTangent> Tangents;
		TArray<int32> Triangles;
		Positions.Reserve(Vertices);
		Normals.Reserve(Vertices);
		UVs.Reserve(Vertices);
		for (const colony::RoofVertex& V : From.vertices)
		{
			Positions.Add(FVector(V.x * 100.0, V.y * 100.0, V.z * 100.0));
			Normals.Add(FVector(V.nx, V.ny, V.nz));
			UVs.Add(FVector2D(V.u * Scale, V.v * Scale));
		}
		// The plain material reads the vertex colour, as linear.
		Colors.Init(FLinearColor::FromSRGBColor(RoofLookSlots[Used].Plain).ToFColor(false), Vertices);
		Tangents.Init(FProcMeshTangent(1.0f, 0.0f, 0.0f), Vertices);
		Triangles.Reserve(static_cast<int32>(From.indices.size()));
		for (size_t I = 0; I + 2 < From.indices.size(); I += 3)
		{
			const int32 T[3] = {static_cast<int32>(From.indices[I]), static_cast<int32>(From.indices[I + 1]), static_cast<int32>(From.indices[I + 2])};
			Triangles.Append({T[0], T[1], T[2]});
			// The way the picture's u and v run over this triangle, for the bumps.
			const FVector E1 = Positions[T[1]] - Positions[T[0]];
			const FVector E2 = Positions[T[2]] - Positions[T[0]];
			const FVector2D D1 = UVs[T[1]] - UVs[T[0]];
			const FVector2D D2 = UVs[T[2]] - UVs[T[0]];
			const double Det = D1.X * D2.Y - D2.X * D1.Y;
			if (FMath::Abs(Det) < 1.0e-12)
			{
				continue;
			}
			const FVector AlongU = (E1 * D2.Y - E2 * D1.Y) / Det;
			const FVector AlongV = (E2 * D1.X - E1 * D2.X) / Det;
			for (const int32 Vertex : T)
			{
				const FVector& N = Normals[Vertex];
				const FVector X = (AlongU - N * FVector::DotProduct(AlongU, N)).GetSafeNormal();
				if (!X.IsNearlyZero())
				{
					Tangents[Vertex] = FProcMeshTangent(X, FVector::DotProduct(AlongV, FVector::CrossProduct(N, X)) < 0.0);
				}
			}
		}
		Mesh->CreateMeshSection(Section, Positions, Triangles, Normals, UVs, Colors, Tangents, false);
		Mesh->SetMaterial(Section, bWall && Wall ? Wall : Sheeted ? Sheeted : Materials[Used].Get());
		Count += Triangles.Num() / 3;
		++Section;
	}
	return Count;
}
