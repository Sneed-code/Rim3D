#include "GoreStump.h"

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"
#include "ProceduralMeshComponent.h"

#include "GoreClothTear.h"
#include "GoreCutShapes.h"
#include "GoreOrganShapes.h"

namespace
{
	TAutoConsoleVariable<int32> GGoreSkinOutline(TEXT("Gore.SkinOutline"), 1,
		TEXT("1: a stump's face is fitted to the skin's own measured edge round the cut, flush with it (a seamless cover over the hole). ")
		TEXT("0: the old round disc sized from the thickness table."), ECVF_Default);

	TAutoConsoleVariable<float> GGoreClothLift(TEXT("Gore.ClothLift"), 0.25f,
		TEXT("On a clothed limb, how far (limb radii) the stump's face stands out past the cut, in front of the sleeve or trouser leg's own end, ")
		TEXT("with the soaked cloth hanging back over the gap. Only where the meshes' bulge past the cut could not be measured."), ECVF_Default);

	/** A cut's own frame: Z out of it, X towards the front. */
	FQuat GoreStumpTurn(const FVector& Outward, const FVector& Front)
	{
		const FVector Out = Outward.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		FVector Ahead = Front - Out * FVector::DotProduct(Front, Out);
		if (Ahead.SizeSquared() < 1e-4)
		{
			Ahead = FVector::CrossProduct(Out, FMath::Abs(Out.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector);
		}
		return FRotationMatrix::MakeFromZX(Out, Ahead).ToQuat();
	}
}

/** A shape of GoreCutShapes.h as one mesh section with what M_GoreCut reads: the cut's own plane in cm (UV0), the tissue
 *  (UV1), the skin's colour (UV2 red and green, UV3 blue). Unreal draws a triangle's front where its corners run clockwise. */
UProceduralMeshComponent* GoreShapeComponent(AActor* Owner, const goreshape::Mesh& Shape, const FLinearColor& Skin, UMaterialInterface* Material)
{
	const int32 Count = static_cast<int32>(Shape.P.size());
	TArray<FVector> Points;
	TArray<FVector> Normals;
	TArray<FColor> Colours;
	TArray<FVector2D> Plane;
	TArray<FVector2D> Tissue;
	TArray<FVector2D> SkinRG;
	TArray<FVector2D> SkinB;
	TArray<int32> Triangles;
	Points.Reserve(Count);
	Normals.Reserve(Count);
	Colours.Reserve(Count);
	Plane.Reserve(Count);
	Tissue.Reserve(Count);
	for (int32 i = 0; i < Count; ++i)
	{
		const goreshape::V3& Point = Shape.P[i];
		const goreshape::V3& Normal = Shape.N[i];
		const goreshape::C4& Colour = Shape.C[i];
		Points.Add(FVector(Point.x, Point.y, Point.z));
		Normals.Add(FVector(Normal.x, Normal.y, Normal.z));
		Colours.Add(FLinearColor(Colour.r, Colour.g, Colour.b, Colour.a).ToFColor(false));
		Plane.Add(FVector2D(Shape.U[i], Shape.V[i]));
		Tissue.Add(FVector2D(Shape.Part[i], Shape.Share[i]));
	}
	SkinRG.Init(FVector2D(Skin.R, Skin.G), Count);
	SkinB.Init(FVector2D(Skin.B, 0.0f), Count);
	Triangles.Reserve(static_cast<int32>(Shape.T.size()));
	for (size_t i = 0; i + 2 < Shape.T.size(); i += 3)
	{
		Triangles.Append({Shape.T[i], Shape.T[i + 2], Shape.T[i + 1]});
	}
	UProceduralMeshComponent* Made = NewObject<UProceduralMeshComponent>(Owner);
	Made->bUseAsyncCooking = false;
	Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Made->SetCanEverAffectNavigation(false);
	Made->bReceivesDecals = false;
	Made->SetCastShadow(true);
	Made->CreateMeshSection(0, Points, Triangles, Normals, Plane, Tissue, SkinRG, SkinB, Colours, TArray<FProcMeshTangent>(), false);
	if (UMaterialInterface* Flesh = Material ? Material : GoreCutMaterial())
	{
		Made->SetMaterial(0, Flesh);
	}
	return Made;
}

UMaterialInterface* GoreCutMaterial()
{
	for (const TCHAR* Path : {TEXT("/Game/Rim3D/Generated/Blood/M_GoreCut.M_GoreCut"), TEXT("/Game/Rim3D/Generated/Blood/M_Gore.M_Gore"),
			 TEXT("/Game/Rim3D/Generated/Blood/M_BloodDrop.M_BloodDrop")})
	{
		if (UMaterialInterface* Found = LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			return Found;
		}
	}
	return nullptr;
}

UProceduralMeshComponent* GoreMakeStump(AActor* Owner, USceneComponent* Parent, FName Socket, const FVector& At, const FVector& Outward,
	const FVector& Front, float RadiusCm, EGoreStumpKind Kind, const FLinearColor& Skin, int32 Seed, float ClothOuter, float DomeCm,
	const FGoreOutline* Outline)
{
	const bool bClothed = ClothOuter > 1.01f;
	if (!Owner || !Parent || RadiusCm <= 0.0f)
	{
		return nullptr;
	}
	// Fitted to the skin's own edge (FGoreOutline): flush with it, no lift, no lip, nothing reaching out past the skin.
	const bool bOutline = Outline && Outline->bValid && GGoreSkinOutline.GetValueOnGameThread() != 0;
	float OutlineMeanRadius = 0.0f;
	float OutlineMeanHeight = 0.0f;
	if (bOutline)
	{
		for (int32 b = 0; b < FGoreOutline::Bins; ++b)
		{
			OutlineMeanRadius += Outline->Radius[b] / FGoreOutline::Bins;
			OutlineMeanHeight += Outline->Height[b] / FGoreOutline::Bins;
		}
	}
	const float R = bOutline && OutlineMeanRadius > 0.5f ? OutlineMeanRadius : RadiusCm;
	// Clothed: a sleeve or trouser leg is thicker than the skin and ends a little past the cut in a closed, rounded end of
	// its own, which hid the meat. The face stands in front of it (and is as wide as the cloth), the soaked cloth hanging
	// back over the gap.
	goreshape::CutFace Cut;
	Cut.radius = R;
	Cut.height = bOutline ? OutlineMeanHeight : 0.0f;
	Cut.fitted = bOutline;
	Cut.lift = bOutline ? 0.0f : (DomeCm >= 0.0f ? FMath::Min(DomeCm, R) : (bClothed ? FMath::Max(GGoreClothLift.GetValueOnGameThread(), 0.0f) * R : 0.0f));
	Cut.clothOuter = bClothed ? ClothOuter : 1.0f;
	Cut.skin = goreshape::C4(Skin.R, Skin.G, Skin.B, 0.3f);
	Cut.kind = Kind == EGoreStumpKind::Neck ? goreshape::CutKind::Neck : (Kind == EGoreStumpKind::TwoBones ? goreshape::CutKind::TwoBones : (Kind == EGoreStumpKind::Meat ? goreshape::CutKind::None : goreshape::CutKind::OneBone));
	Cut.seed = static_cast<uint32>(Seed);
	Cut.edge = [Outline, bOutline, R](float Theta, float& OutRadius, float& OutHeight)
	{
		OutRadius = R;
		OutHeight = 0.0f;
		if (bOutline)
		{
			Outline->At(Theta, OutRadius, OutHeight);
		}
	};
	if (bOutline && Outline->bInner)
	{
		Cut.floor = [Outline](float F, float Theta) { return Outline->InnerAt(F, Theta); };
	}
	UProceduralMeshComponent* Stump = GoreShapeComponent(Owner, goreshape::makeCutFace(Cut), Skin);
	Stump->SetupAttachment(Parent, Socket);
	Stump->RegisterComponent();
	Stump->SetWorldLocationAndRotation(At, GoreStumpTurn(Outward, Front));
	Stump->SetWorldScale3D(FVector::OneVector);
	return Stump;
}

UMaterialInterface* GoreFrayMaterial()
{
	return LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rim3D/Generated/Blood/M_ClothFray.M_ClothFray"), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

UProceduralMeshComponent* GoreMakeTornCuff(AActor* Owner, USceneComponent* Parent, FName Socket, const FVector& At, const FVector& Outward, const FVector& Front,
	const FGoreOutline& Outline, float OutCm, int32 Tear, const FLinearColor& Cloth, float Scale, int32 Seed)
{
	UMaterialInterface* Material = GoreFrayMaterial();
	if (!Owner || !Parent || !Material || !Outline.bValid || Tear < 1)
	{
		return nullptr;
	}
	const auto Edge = [&Outline, OutCm](float Theta, float& OutRadius, float& OutHeight)
	{
		Outline.At(Theta, OutRadius, OutHeight);
		OutRadius += OutCm;
	};
	const goreshape::Mesh Shape = goreshape::makeTornCuff(Edge, static_cast<goreshape::TearKind>(FMath::Min(Tear, 4)), goreshape::C4(Cloth.R, Cloth.G, Cloth.B, 0.7f),
		FMath::Clamp(Scale, 0.5f, 1.5f), static_cast<uint32>(Seed));
	UProceduralMeshComponent* Cuff = GoreShapeComponent(Owner, Shape, FLinearColor::White, Material);
	Cuff->SetCullDistance(6000.0f);
	Cuff->SetupAttachment(Parent, Socket);
	Cuff->RegisterComponent();
	Cuff->SetWorldLocationAndRotation(At, GoreStumpTurn(Outward, Front));
	Cuff->SetWorldScale3D(FVector::OneVector);
	return Cuff;
}

UProceduralMeshComponent* GoreMakeGibChunk(AActor* Owner, USceneComponent* Parent, EGoreGibKind Kind, float SizeCm, const FLinearColor& Skin, int32 Seed)
{
	if (!Owner || !Parent || SizeCm <= 0.0f)
	{
		return nullptr;
	}
	goreshape::ScrapKind Scrap = goreshape::ScrapKind::Meat;
	switch (Kind)
	{
	case EGoreGibKind::Meat: Scrap = goreshape::ScrapKind::Meat; break;
	case EGoreGibKind::Bone: Scrap = goreshape::ScrapKind::Bone; break;
	case EGoreGibKind::Rib: Scrap = goreshape::ScrapKind::Rib; break;
	case EGoreGibKind::Offal: Scrap = goreshape::ScrapKind::Clot; break;
	}
	UProceduralMeshComponent* Chunk = GoreShapeComponent(Owner, goreshape::makeScrap(Scrap, SizeCm, goreshape::C4(Skin.R, Skin.G, Skin.B, 0.3f), static_cast<uint32>(Seed)), Skin);
	Chunk->SetupAttachment(Parent);
	Chunk->RegisterComponent();
	return Chunk;
}
