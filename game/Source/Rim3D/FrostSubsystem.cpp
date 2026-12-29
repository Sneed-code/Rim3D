#include "FrostSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "ProceduralMeshComponent.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "SlowTime.h"
#include "StaticMeshAttributes.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "LooseSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "SpellFxData.h"
#include "SpellGasSubsystem.h"
#include "WindSubsystem.h"
#include "WorkPool.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Events.h"
#include "ColonySim/FireSolids.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>

namespace
{
	TAutoConsoleVariable<int32> GFrostMostBodies(
		TEXT("Spells.IcedBodies"), 12, TEXT("How many bodies at once are drawn in ice; the others only stand stiff (12)."), ECVF_Default);

	TAutoConsoleVariable<float> GFrostMetres(
		TEXT("Spells.IceMetres"), 80.0f, TEXT("Metres from the eye past which no ice is made."), ECVF_Default);

	constexpr float FrostCatchSeconds = 0.45f;  // the wind drives them back for that long (the sim's push) before the ice holds them stiff
	constexpr float FrostSettles = 0.16f;       // seconds the ice lags behind the wind: it is worked out meanwhile
	constexpr float FrostMakeAt[] = {0.20f, 0.55f, 1.30f};  // the wind's age when the ice on the place is worked out, each time with all that struck
	constexpr float FrostMeltsAt = 9.0f;        // the wind's age when the ice on the place begins to melt
	constexpr float FrostMeltSeconds = 5.0f;
	constexpr int32 FrostMostPieces = 90;       // broken pieces lying about at once
	constexpr float FrostSkinFat = 0.022f;      // metres: the little balls a body's skin is made of
	constexpr int32 FrostBitShapes = 4;
	constexpr int32 FrostEachShape = static_cast<int32>(frostbits::Most) / FrostBitShapes + 1;
	constexpr float FrostBitHalf = 10.0f;       // cm: half as long as a splinter is modelled

	uint32 FrostId(colony::Entity Thing) { return static_cast<uint32>(Thing); }

	FVector FrostVector(const colony::ice::V3& V) { return FVector(static_cast<double>(V.x), static_cast<double>(V.y), static_cast<double>(V.z)); }
	colony::ice::V3 FrostPlace(const FVector& V) { return {static_cast<float>(V.X), static_cast<float>(V.Y), static_cast<float>(V.Z)}; }

	/** Metres to centimetres; the triangles turned over, since the engine sees a face from the other side. Any thread. */
	void FrostConvert(const colony::ice::Mesh& From, FIceMesh& Out)
	{
		const int32 Count = static_cast<int32>(From.vertices.size());
		Out.Places.Reserve(Count);
		Out.Normals.Reserve(Count);
		Out.Shares.Reserve(Count);
		Out.OutA.Reserve(Count);
		Out.OutB.Reserve(Count);
		for (const colony::ice::Vertex& V : From.vertices)
		{
			const FVector At = FrostVector(V.at) * 100.0;
			const FVector Grown = At - FrostVector(V.root) * 100.0;
			Out.Places.Add(At);
			Out.Normals.Add(FrostVector(V.normal));
			Out.Shares.Emplace(static_cast<double>(V.white), static_cast<double>(V.deep));
			Out.OutA.Emplace(Grown.X, Grown.Y);
			Out.OutB.Emplace(Grown.Z, static_cast<double>(V.when));
		}
		Out.Triangles.Reserve(static_cast<int32>(From.triangles.size()));
		for (size_t T = 0; T + 2 < From.triangles.size(); T += 3)
		{
			Out.Triangles.Add(static_cast<int32>(From.triangles[T]));
			Out.Triangles.Add(static_cast<int32>(From.triangles[T + 2]));
			Out.Triangles.Add(static_cast<int32>(From.triangles[T + 1]));
		}
	}

	/** Its pieces, `Blow` in its own space (metres). Any thread. */
	void FrostCut(FIceMade& Made, const colony::ice::V3& Blow)
	{
		for (const colony::ice::Chunk& Chunk : Made.Shape.shatter(Blow))
		{
			FIcePiece& Piece = Made.Pieces.AddDefaulted_GetRef();
			FrostConvert(Chunk.mesh, Piece.Mesh);
			Piece.Middle = FrostVector(Chunk.middle) * 100.0;
			Piece.Kg = FMath::Max(0.03f, Chunk.litres * 0.9f);
		}
	}

	/** The skin of everything drawn on a body in the pose it has, in `Space`, metres: every place once, none farther from the next than a ball is wide. */
	void FrostSkin(const AActor& Whose, const FTransform& Space, std::vector<colony::ice::Point>& Out)
	{
		TSet<FIntVector> Taken;
		const auto Put = [&Taken, &Out](const FVector& Cm)
		{
			const FIntVector Cell(FMath::FloorToInt32(Cm.X / 1.3), FMath::FloorToInt32(Cm.Y / 1.3), FMath::FloorToInt32(Cm.Z / 1.3));
			bool bAlready = false;
			Taken.Add(Cell, &bAlready);
			if (!bAlready)
			{
				Out.push_back({FrostPlace(Cm * 0.01), FrostSkinFat});
			}
		};
		TInlineComponentArray<USkeletalMeshComponent*> Meshes;
		Whose.GetComponents(Meshes);
		for (USkeletalMeshComponent* Mesh : Meshes)
		{
			const USkeletalMesh* Asset = Mesh && Mesh->IsVisible() && !Mesh->bHiddenInGame ? Mesh->GetSkeletalMeshAsset() : nullptr;
			FSkeletalMeshRenderData* Data = Asset ? Asset->GetResourceForRendering() : nullptr;
			if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
			{
				continue;
			}
			const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
			const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
			const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
			const TArray<FMatrix44f>& InvRef = Asset->GetRefBasesInvMatrix();
			// What is worn follows the body's skeleton: its bones are asked for by name.
			const USkinnedMeshComponent* Leader = Mesh->LeaderPoseComponent.Get();
			const USkinnedMeshComponent* Posed = Leader ? Leader : Mesh;
			const TArray<FTransform>& Bones = Posed->GetComponentSpaceTransforms();
			const uint32 Count = Positions.GetNumVertices();
			if (Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count || Bones.IsEmpty())
			{
				continue;
			}
			TArray<FMatrix44f> Skin;
			Skin.SetNum(InvRef.Num());
			for (int32 B = 0; B < InvRef.Num(); ++B)
			{
				const int32 From = Leader ? Leader->GetBoneIndex(Mesh->GetBoneName(B)) : B;
				Skin[B] = Bones.IsValidIndex(From) ? InvRef[B] * FMatrix44f(Bones[From].ToMatrixWithScale()) : FMatrix44f::Identity;
			}
			const FTransform ToSpace = Mesh->GetComponentTransform().GetRelativeTransform(Space);
			const uint32 Influences = Weights.GetMaxBoneInfluences();
			TArray<FVector> Places;
			Places.Init(FVector::ZeroVector, static_cast<int32>(Count));
			TArray<bool> Good;
			Good.Init(false, static_cast<int32>(Count));
			for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
			{
				if (!Mesh->IsMaterialSectionShown(Section.MaterialIndex, 0))
				{
					continue;
				}
				for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Count; ++V)
				{
					const FVector3f Ref = Positions.VertexPosition(V);
					FVector3f Sum = FVector3f::ZeroVector;
					float Total = 0.0f;
					for (uint32 K = 0; K < Influences; ++K)
					{
						const float W = static_cast<float>(Weights.GetBoneWeight(V, K));
						const int32 Local = static_cast<int32>(Weights.GetBoneIndex(V, K));
						if (W <= 0.0f || !Section.BoneMap.IsValidIndex(Local) || !Skin.IsValidIndex(Section.BoneMap[Local]))
						{
							continue;
						}
						Sum += FVector3f(Skin[Section.BoneMap[Local]].TransformPosition(Ref)) * W;
						Total += W;
					}
					if (Total > 0.0f)
					{
						Places[static_cast<int32>(V)] = ToSpace.TransformPosition(FVector(Sum / Total));
						Good[static_cast<int32>(V)] = true;
						Put(Places[static_cast<int32>(V)]);
					}
				}
			}
			// Big faces (a machine's plates) are filled in between their corners.
			TArray<uint32> Sides;
			Lod.MultiSizeIndexContainer.GetIndexBuffer(Sides);
			for (int32 T = 0; T + 2 < Sides.Num() && Out.size() < 60000; T += 3)
			{
				const int32 A = static_cast<int32>(Sides[T]), B = static_cast<int32>(Sides[T + 1]), C = static_cast<int32>(Sides[T + 2]);
				if (!Good.IsValidIndex(A) || !Good.IsValidIndex(B) || !Good.IsValidIndex(C) || !Good[A] || !Good[B] || !Good[C])
				{
					continue;
				}
				const double Long = FMath::Max3(FVector::Dist(Places[A], Places[B]), FVector::Dist(Places[B], Places[C]), FVector::Dist(Places[C], Places[A]));
				const int32 Parts = FMath::Min(FMath::FloorToInt32(Long / 2.6), 60);
				for (int32 I = 0; Parts > 0 && I <= Parts + 1; ++I)
				{
					for (int32 J = 0; J <= Parts + 1 - I; ++J)
					{
						const double U = static_cast<double>(I) / (Parts + 1), W = static_cast<double>(J) / (Parts + 1);
						Put(Places[A] + (Places[B] - Places[A]) * U + (Places[C] - Places[A]) * W);
					}
				}
			}
		}
	}

	/** A splinter: an uneven crystal, pointed at both ends, its faces flat. Ten centimetres each way along X, drawn as small as it is. */
	UStaticMesh* FrostSplinter(UObject* Outer, UMaterialInterface* Material, int32 Which)
	{
		FRandomStream Dice(4711 + Which * 97);
		const int32 Sides = 5 + Which % 2;
		TArray<FVector3f> Points;
		Points.Add(FVector3f(-FrostBitHalf, Dice.FRandRange(-1.5f, 1.5f), Dice.FRandRange(-1.5f, 1.5f)));
		constexpr float Rings[] = {-0.55f, 0.40f};
		for (const float Ring : Rings)
		{
			for (int32 S = 0; S < Sides; ++S)
			{
				const float Turn = UE_TWO_PI * (static_cast<float>(S) + Dice.FRandRange(-0.25f, 0.25f)) / static_cast<float>(Sides);
				const float Wide = FrostBitHalf * Dice.FRandRange(0.65f, 1.0f);
				Points.Add(FVector3f((Ring + Dice.FRandRange(-0.22f, 0.22f)) * FrostBitHalf, FMath::Cos(Turn) * Wide, FMath::Sin(Turn) * Wide));
			}
		}
		Points.Add(FVector3f(FrostBitHalf, Dice.FRandRange(-2.0f, 2.0f), Dice.FRandRange(-2.0f, 2.0f)));
		const int32 End = Points.Num() - 1;
		TArray<FIntVector> Faces;
		for (int32 S = 0; S < Sides; ++S)
		{
			const int32 N = (S + 1) % Sides;
			Faces.Add(FIntVector(0, 1 + S, 1 + N));
			Faces.Add(FIntVector(1 + S, 1 + Sides + S, 1 + Sides + N));
			Faces.Add(FIntVector(1 + S, 1 + Sides + N, 1 + N));
			Faces.Add(FIntVector(End, 1 + Sides + N, 1 + Sides + S));
		}
		FMeshDescription Description;
		FStaticMeshAttributes Attributes(Description);
		Attributes.Register();
		const FPolygonGroupID Group = Description.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = FName(TEXT("Ice"));
		TArray<FVertexID> Vertices;
		for (const FVector3f& Point : Points)
		{
			const FVertexID Vertex = Description.CreateVertex();
			Attributes.GetVertexPositions()[Vertex] = Point;
			Vertices.Add(Vertex);
		}
		for (const FIntVector& Side : Faces)
		{
			// Whichever way round it was listed, it looks outward.
			FIntVector Face = Side;
			FVector3f Normal = FVector3f::CrossProduct(Points[Face.Z] - Points[Face.X], Points[Face.Y] - Points[Face.X]).GetSafeNormal();
			const FVector3f Middle = (Points[Face.X] + Points[Face.Y] + Points[Face.Z]) / 3.0f;
			if (FVector3f::DotProduct(Normal, Middle) < 0.0f)
			{
				Swap(Face.Y, Face.Z);
				Normal = -Normal;
			}
			TArray<FVertexInstanceID> Corners;
			for (const int32 Index : {Face.X, Face.Y, Face.Z})
			{
				const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertices[Index]);
				Attributes.GetVertexInstanceNormals()[Instance] = Normal;
				Attributes.GetVertexInstanceTangents()[Instance] = FVector3f::CrossProduct(Normal, FVector3f::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
				Attributes.GetVertexInstanceBinormalSigns()[Instance] = 1.0f;
				Attributes.GetVertexInstanceColors()[Instance] = FVector4f(1.0f, 1.0f, 1.0f, 1.0f);
				Attributes.GetVertexInstanceUVs().Set(Instance, 0, FVector2f(Which == 3 ? 0.9f : 0.45f, 0.03f));  // how white, how deep (IceLook.ush)
				Corners.Add(Instance);
			}
			Description.CreateTriangle(Group, Corners);
		}
		UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, FName(TEXT("Ice"))));
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Params.bMarkPackageDirty = false;
		Params.bCommitMeshDescription = false;
		Mesh->BuildFromMeshDescriptions({&Description}, Params);
		return Mesh;
	}
}

bool UFrostSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UFrostSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFrostSubsystem, STATGROUP_Tickables);
}

void UFrostSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UFrostSubsystem::OnSimEvent);
	}
}

void UFrostSubsystem::Deinitialize()
{
	if (USimSubsystem* Source = Bridge.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	Forget();
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Super::Deinitialize();
}

void UFrostSubsystem::Forget()
{
	// (What a worker still makes is let go of when it is done: it owns all it reads.)
	const auto Gone = [](const TWeakObjectPtr<UProceduralMeshComponent>& Held)
	{
		if (UProceduralMeshComponent* Mesh = Held.Get())
		{
			Mesh->DestroyComponent();
		}
	};
	for (const FBlast& Blast : Blasts)
	{
		Gone(Blast.Ice);
	}
	for (const TPair<uint32, FBody>& Body : Bodies)
	{
		Gone(Body.Value.Ice);
	}
	for (const FBreak& One : Breaks)
	{
		Gone(One.Old);
	}
	ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld());
	for (const FPieceUp& Piece : Pieces)
	{
		if (Loose && Piece.Loose != 0)
		{
			Loose->Release(Piece.Loose);
		}
		Gone(Piece.Mesh);
	}
	Blasts.Reset();
	Bodies.Reset();
	Breaks.Reset();
	Pieces.Reset();
	Stiff.Reset();
	Caught.Reset();
	Bits.clear();
}

bool UFrostSubsystem::EnsureScene()
{
	if (!bArtTried)
	{
		bArtTried = true;
		IceMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::IceMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		BitMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::IceBitMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!IceMaterial || !BitMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step spell-art): what freezes only stands still"), SpellFxData::IceMaterial);
		}
	}
	if (Holder || !IceMaterial || !BitMaterial)
	{
		return Holder != nullptr;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("FrostRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	for (int32 Which = 0; Which < FrostBitShapes; ++Which)
	{
		UStaticMesh* Shape = FrostSplinter(this, BitMaterial, Which);
		BitShapes.Add(Shape);
		UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(Holder);
		Mesh->SetStaticMesh(Shape);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Mesh->bVisibleInRayTracing = false;
		Mesh->bAffectDistanceFieldLighting = false;
		Mesh->SetupAttachment(Root);
		Mesh->SetVisibility(false);
		Mesh->RegisterComponent();
		BitMeshes.Add(Mesh);
	}
	return true;
}

AActor* UFrostSubsystem::ActorOf(uint32 Thing) const
{
	const colony::Entity Id = static_cast<colony::Entity>(Thing);
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (ASimPawnActor* Pawn = Pawns ? Pawns->FindPawn(Id) : nullptr)
	{
		return Pawn;
	}
	const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	return Animals ? Animals->FindAnimal(Id) : nullptr;
}

float UFrostSubsystem::Fineness(const FVector& At) const
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const double Metres = PC && PC->PlayerCameraManager ? FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At) * 0.01 : 0.0;
	return Metres > static_cast<double>(GFrostMetres.GetValueOnGameThread()) ? 0.0f : Metres > 35.0 ? 0.55f : Metres > 16.0 ? 0.75f : 1.0f;
}

UProceduralMeshComponent* UFrostSubsystem::Show(UProceduralMeshComponent* Mesh, const FIceMesh& From, UMaterialInstanceDynamic*& Material, const FTransform& Space)
{
	const double Began = FPlatformTime::Seconds();
	if (!Mesh)
	{
		Mesh = NewObject<UProceduralMeshComponent>(Holder);
		Mesh->bUseAsyncCooking = false;
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Mesh->bVisibleInRayTracing = false;
		Mesh->bAffectDistanceFieldLighting = false;
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteRotation(true);
		Mesh->SetUsingAbsoluteScale(true);
		Material = UMaterialInstanceDynamic::Create(IceMaterial, Mesh);
		Mesh->SetMaterial(0, Material);
		Mesh->RegisterComponent();
	}
	Mesh->SetWorldTransform(Space);
	Mesh->CreateMeshSection(0, From.Places, From.Triangles, From.Normals, From.Shares, From.OutA, From.OutB, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	Mesh->SetMaterial(0, Material);
	Stats.MostTriangles = FMath::Max(Stats.MostTriangles, From.Triangles.Num() / 3);
	Stats.WorstShowMs = FMath::Max(Stats.WorstShowMs, static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0));
	return Mesh;
}

void UFrostSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		Stiff.Reset();
		Caught.Reset();
		return;
	}
	Source->AdvanceFrame(DeltaTime);
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		BuiltGeneration = Source->GetSimGeneration();
		Forget();
	}
	const colony::Snapshot& Now = Source->GetCurrentSnapshot();
	if (Now.coldBlasts.empty() && Now.frozen.empty() && Blasts.IsEmpty() && Bodies.IsEmpty() && Breaks.IsEmpty() && Pieces.IsEmpty() && Bits.empty())
	{
		Stiff.Reset();
		Caught.Reset();
		return;
	}
	const double Began = FPlatformTime::Seconds();
	// The sim's own time: it goes faster with the game and stands still with it.
	const float Delta = DeltaTime * static_cast<float>(FMath::Max(Source->GetSpeed(), 0));
	Stiff.Reset();
	Caught.Reset();
	for (const colony::FrozenView& View : Now.frozen)
	{
		// The wind has them first: they are driven back and stagger, and stiffen in the pose that leaves them in.
		(View.most - View.left < FrostCatchSeconds ? Caught : Stiff).Add(FrostId(View.thing));
	}
	if (EnsureScene())
	{
		TickBlasts(*Source, Now, Delta);
		TickBodies(*Source, Now, Delta);
		TickBreaks();
		TickPieces(Delta);
		TickBits(*Source, Delta);
	}
	Stats.WorstFrameMs = FMath::Max(Stats.WorstFrameMs, static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0));
}

// ---------------------------------------------------------------------------------------------------------------------
// The wind and the ice on the place

void UFrostSubsystem::TakeSite(FBlast& Blast, const USimSubsystem& Source, const colony::ColdBlastView& View) const
{
	const colony::Map& Map = Source.GetSim()->map();
	const float Half = View.reach * 0.72f;
	const float X = View.x + View.dx * View.reach * 0.55f;
	const float Y = View.y + View.dy * View.reach * 0.55f;
	Blast.Level = Map.levelNear(View.x, View.y, View.z, 0);
	colony::fireBlocks(*Source.GetSim(), X, Y, Half, Blast.Level, Blast.Site.blocks);
	Blast.Site.net = 57;
	Blast.Site.step = 2.0f * Half / static_cast<float>(Blast.Site.net - 1);
	Blast.Site.x = X - Half;
	Blast.Site.y = Y - Half;
	Blast.Site.ground.resize(static_cast<size_t>(Blast.Site.net * Blast.Site.net));
	for (int32 J = 0; J < Blast.Site.net; ++J)
	{
		for (int32 I = 0; I < Blast.Site.net; ++I)
		{
			const float GX = FMath::Clamp(Blast.Site.x + Blast.Site.step * static_cast<float>(I), 0.05f, static_cast<float>(Map.width()) - 0.05f);
			const float GY = FMath::Clamp(Blast.Site.y + Blast.Site.step * static_cast<float>(J), 0.05f, static_cast<float>(Map.height()) - 0.05f);
			Blast.Site.ground[static_cast<size_t>(J * Blast.Site.net + I)] = Map.heightAt(GX, GY, Blast.Level) + FMath::Max(0.0f, Map.waterDepthAt(GX, GY, Blast.Level));
		}
	}
	Blast.bSited = true;
}

void UFrostSubsystem::StartBlast(FBlast& Blast, const USimSubsystem& Source, const colony::ColdBlastView& View)
{
	TakeSite(Blast, Source, View);
	const FVector Mouth = Source.GetWorldOrigin() + FVector(View.x, View.y, View.z) * 100.0;
	const FVector Way = FVector(View.dx, View.dy, View.dz).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector Floor(Mouth.X, Mouth.Y, Source.GetWorldOrigin().Z + 100.0 * static_cast<double>(Source.GetSim()->map().heightAt(View.x, View.y, Blast.Level)));
	if (USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>())
	{
		Blast.Gas = Gas->Blow(Floor, Mouth, Way, View.reach, View.mouth, View.speed, Blast.Level);
	}
	// Leaves, hair, cloth and smoke are blown away by it.
	if (UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>())
	{
		Wind->Blow(Mouth + Way * 150.0, 2.5f, false);
		Wind->Blow(Mouth + Way * (55.0 * static_cast<double>(View.reach)), 3.0f, false);
	}
	if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
	{
		Sounds->PlayCue(TEXT("Spell_ColdBlast"), Mouth + Way * 120.0);
	}
	++Stats.Blasts;
}

void UFrostSubsystem::TickBlasts(const USimSubsystem& Source, const colony::Snapshot& Now, float Delta)
{
	const FVector Origin = Source.GetWorldOrigin();
	for (FBlast& Blast : Blasts)
	{
		Blast.bSeen = false;
	}
	for (const colony::ColdBlastView& View : Now.coldBlasts)
	{
		FBlast* Blast = Blasts.FindByPredicate([&View](const FBlast& One) { return One.Id == View.id; });
		if (!Blast)
		{
			Blast = &Blasts.AddDefaulted_GetRef();
			Blast->Id = View.id;
			Blast->Age = View.age;
			StartBlast(*Blast, Source, View);
		}
		Blast->bSeen = true;
		if (USpellGasSubsystem* Gas = Blast->Gas != 0 ? GetWorld()->GetSubsystem<USpellGasSubsystem>() : nullptr)
		{
			Gas->MoveBlow(Blast->Gas, Origin + FVector(View.x, View.y, View.z) * 100.0, View.blowing);
		}
		if (View.blowing && Delta > 0.0f)
		{
			// Splinters all the while it blows, 720 a second.
			const float To = FMath::Min(Blast->BlownFor + Delta, View.seconds);
			const int32 Count = FMath::FloorToInt32(720.0f * To) - FMath::FloorToInt32(720.0f * Blast->BlownFor);
			Blast->BlownFor = To;
			frostbits::Blow(Bits, View.x, View.y, View.z, View.dx, View.dy, View.dz, View.mouth, View.speed, Count, Luck);
		}
		for (size_t I = static_cast<size_t>(Blast->Strikes.Num()); I < View.strikes.size(); ++I)
		{
			const colony::ColdBlastView::Strike& From = View.strikes[I];
			FStrike& Strike = Blast->Strikes.AddDefaulted_GetRef();
			Strike.Hit = colony::ice::Hit{{From.x, From.y, From.z}, {From.wx, From.wy, From.wz}, From.cold, Blast->Age};
			Strike.bThing = From.thing != colony::kNoEntity;
			Strike.Thing = FrostId(From.thing);
			Strike.bPawn = From.pawn;
		}
	}
	for (int32 I = Blasts.Num() - 1; I >= 0; --I)
	{
		FBlast& Blast = Blasts[I];
		const float BlastDelta = Rim3DSlowTime::EffectSeconds(GetWorld(), Blast.Age, Delta);
		Blast.Age += BlastDelta;
		if (Blast.Making.IsValid() && Blast.Making.IsReady())
		{
			const FMade Made = Blast.Making.Consume();
			if (Made.IsValid() && !Made->Mesh.Triangles.IsEmpty())
			{
				UMaterialInstanceDynamic* Own = Blast.Material.Get();
				Blast.Ice = Show(Blast.Ice.Get(), Made->Mesh, Own, FTransform(Origin));
				Blast.Material = Own;
				++Stats.WorldIce;
			}
			else if (UProceduralMeshComponent* Mesh = Blast.Ice.Get())
			{
				Mesh->ClearAllMeshSections();
			}
			Stats.WorstMakeMs = FMath::Max(Stats.WorstMakeMs, Made.IsValid() ? Made->Milliseconds : 0.0f);
		}
		// Worked out a few times while it is struck, each time from all of it, so what lies there only grows.
		bool bDue = Blast.bRemake;
		for (const float At : FrostMakeAt)
		{
			bDue |= Blast.NextMake < At && Blast.Age >= At && Blast.Strikes.Num() > Blast.MadeOf;
		}
		if (bDue && !Blast.Making.IsValid() && Blast.bSited)
		{
			Blast.bRemake = false;
			Blast.NextMake = Blast.Age;
			Blast.MadeOf = Blast.Strikes.Num();
			std::vector<colony::ice::Hit> Hits;
			FVector Middle = FVector::ZeroVector;
			for (const FStrike& Strike : Blast.Strikes)
			{
				if (!Strike.bPawn)
				{
					Hits.push_back(Strike.Hit);
					Middle += FrostVector(Strike.Hit.at);
				}
			}
			const float Fine = Hits.empty() ? 0.0f : Fineness(Origin + Middle * (100.0 / static_cast<double>(Hits.size())));
			if (Fine > 0.0f)
			{
				colony::ice::Numbers Numbers = colony::ice::worldNumbers(Blast.Id * 2654435761u + 5u);
				Numbers.cell /= Fine;
				Blast.Making = RimWork::Run([Numbers, Site = Blast.Site, Hits = MoveTemp(Hits)]() -> FMade
				{
					const double Start = FPlatformTime::Seconds();
					FMade Made = MakeShared<FIceMade, ESPMode::ThreadSafe>();
					FrostConvert(colony::ice::onSite(Numbers, Site, Hits), Made->Mesh);
					Made->Milliseconds = static_cast<float>((FPlatformTime::Seconds() - Start) * 1000.0);
					return Made;
				});
			}
			else if (UProceduralMeshComponent* Mesh = Hits.empty() ? Blast.Ice.Get() : nullptr)
			{
				Mesh->ClearAllMeshSections();
			}
		}
		Blast.Melt = FMath::Clamp((Blast.Age - FrostMeltsAt) / FrostMeltSeconds, 0.0f, 1.0f);
		if (UMaterialInstanceDynamic* Own = Blast.Material.Get())
		{
			Own->SetScalarParameterValue(TEXT("Clock"), Blast.Age - FrostSettles);
			Own->SetScalarParameterValue(TEXT("Melt"), Blast.Melt);
		}
		if (!Blast.bSeen && Blast.Melt >= 1.0f && !Blast.Making.IsValid())
		{
			if (UProceduralMeshComponent* Mesh = Blast.Ice.Get())
			{
				Mesh->DestroyComponent();
			}
			Blasts.RemoveAt(I);
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Bodies

void UFrostSubsystem::MakeBody(FBody& Body, uint32 Thing, const AActor& Whose, const USimSubsystem& Source)
{
	Body.bAsked = true;
	Body.Now = FTransform(Whose.GetActorQuat(), Whose.GetActorLocation());
	const float Fine = Fineness(Body.Now.GetLocation());
	int32 Shown = 0;
	for (const TPair<uint32, FBody>& Other : Bodies)
	{
		Shown += Other.Value.bAsked ? 1 : 0;
	}
	if (Fine <= 0.0f || Shown > GFrostMostBodies.GetValueOnGameThread() || Whose.IsHidden())
	{
		return;
	}
	std::vector<colony::ice::Point> Skin;
	FrostSkin(Whose, Body.Now, Skin);
	if (Skin.empty())
	{
		return;
	}
	// What struck it, seen from it. None known (a loaded game): from the wind's side.
	const FVector Origin = Source.GetWorldOrigin();
	std::vector<colony::ice::Hit> Hits;
	const FVector Way = Body.Now.InverseTransformVectorNoScale(Body.Way);
	for (const FBlast& Blast : Blasts)
	{
		for (const FStrike& Strike : Blast.Strikes)
		{
			if (Strike.bPawn && Strike.Thing == Thing)
			{
				colony::ice::Hit Hit = Strike.Hit;
				Hit.at = FrostPlace(Body.Now.InverseTransformPosition(Origin + FrostVector(Strike.Hit.at) * 100.0) * 0.01);
				Hit.way = FrostPlace(Body.Now.InverseTransformVectorNoScale(FrostVector(Strike.Hit.way)));
				Hits.push_back(Hit);
			}
		}
	}
	FRandomStream Dice(static_cast<int32>(Body.Seed));
	for (int32 I = static_cast<int32>(Hits.size()); I < 40; ++I)
	{
		const colony::ice::Point& On = Skin[static_cast<size_t>(Dice.RandRange(0, static_cast<int32>(Skin.size()) - 1))];
		Hits.push_back(colony::ice::Hit{On.at, FrostPlace(Way), 0.5f, 0.0f});
	}
	// It takes hold in the order it was struck, quicker than that.
	float First = Hits.front().when;
	for (const colony::ice::Hit& Hit : Hits)
	{
		First = FMath::Min(First, Hit.when);
	}
	for (colony::ice::Hit& Hit : Hits)
	{
		Hit.when = FMath::Min((Hit.when - First) * 0.6f, 0.25f);
	}
	colony::ice::Numbers Numbers;
	Numbers.seed = Body.Seed | 1u;
	Numbers.cell /= Fine;
	// A big beast's ice is worked out as coarsely as it is big.
	FBox Box(ForceInit);
	for (const colony::ice::Point& On : Skin)
	{
		Box += FrostVector(On.at);
	}
	const float Big = FMath::Max(1.0f, static_cast<float>(Box.GetSize().GetMax()) / 2.1f);
	Numbers.cell *= Big;
	Numbers.most *= FMath::Sqrt(Big);
	Numbers.spread *= Big;
	Numbers.spikeLong *= FMath::Sqrt(Big);
	if (Numbers.cell > 0.021f)
	{
		for (colony::ice::Point& On : Skin)
		{
			On.fat = FMath::Max(On.fat, Numbers.cell * 1.05f);
		}
	}
	Body.Making = RimWork::Run([Numbers, Skin = MoveTemp(Skin), Hits = MoveTemp(Hits), To = FrostPlace(Way)]() -> FMade
	{
		const double Start = FPlatformTime::Seconds();
		FMade Made = MakeShared<FIceMade, ESPMode::ThreadSafe>();
		Made->Shape = colony::ice::Shape::onBody(Numbers, Skin, Hits, To);
		FrostConvert(Made->Shape.mesh(), Made->Mesh);
		Made->Milliseconds = static_cast<float>((FPlatformTime::Seconds() - Start) * 1000.0);
		return Made;
	});
}

void UFrostSubsystem::TickBodies(const USimSubsystem& Source, const colony::Snapshot& Now, float Delta)
{
	for (TPair<uint32, FBody>& Pair : Bodies)
	{
		Pair.Value.bSeen = false;
	}
	bool bRoom = true;  // one body's skin a frame
	for (const colony::FrozenView& View : Now.frozen)
	{
		AActor* Whose = ActorOf(FrostId(View.thing));
		if (!Whose)
		{
			continue;  // a thing: its ice is the place's
		}
		FBody* Known = Bodies.Find(FrostId(View.thing));
		const bool bNew = !Known;
		FBody& Body = Known ? *Known : Bodies.Add(FrostId(View.thing));
		Body.bSeen = true;
		Body.Whose = Whose;
		Body.Seed = View.seed;
		Body.Left = View.left;
		Body.Way = FVector(View.wx, View.wy, View.wz).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		Stats.StiffFrames += 1;
		const bool bHeld = Stiff.Contains(FrostId(View.thing));
		if (bNew && !bHeld)
		{
			if (ASimPawnActor* Pawn = Cast<ASimPawnActor>(Whose))
			{
				Pawn->PlayHitClip(Body.Way, true);
			}
		}
		if (Body.bHeld && bHeld && !Body.bAsked && bRoom)
		{
			// (Not in its first stiff frame: then its skeleton may still be on the move.)
			MakeBody(Body, FrostId(View.thing), *Whose, Source);
			bRoom = false;
		}
		Body.bHeld = bHeld;
	}
	for (auto It = Bodies.CreateIterator(); It; ++It)
	{
		FBody& Body = It.Value();
		if (const AActor* Whose = Body.Whose.Get(); Whose && Body.bSeen)
		{
			Body.Now = FTransform(Whose->GetActorQuat(), Whose->GetActorLocation());
		}
		if (Body.Making.IsValid() && Body.Making.IsReady())
		{
			Body.Made = Body.Making.Consume();
			if (Body.Made.IsValid() && !Body.Made->Mesh.Triangles.IsEmpty() && Body.bSeen)
			{
				UMaterialInstanceDynamic* Own = nullptr;
				Body.Ice = Show(nullptr, Body.Made->Mesh, Own, Body.Now);
				Body.Material = Own;
				Body.Made->Mesh = FIceMesh();  // the graphics card has it; the shape is kept to break it
				Body.Clock = 0.0f;
				++Stats.BodiesIced;
				Stats.WorstMakeMs = FMath::Max(Stats.WorstMakeMs, Body.Made->Milliseconds);
			}
		}
		Body.Clock += Delta;
		if (UProceduralMeshComponent* Mesh = Body.Ice.Get())
		{
			Mesh->SetWorldTransform(Body.Now);
		}
		if (UMaterialInstanceDynamic* Own = Body.Material.Get())
		{
			Own->SetScalarParameterValue(TEXT("Clock"), Body.Clock);
			// Wet and thinner in its last seconds: one can see it give.
			Own->SetScalarParameterValue(TEXT("Melt"), 0.45f * FMath::Clamp(1.0f - Body.Left / 1.6f, 0.0f, 1.0f));
		}
		if (!Body.bSeen && !Body.Making.IsValid())
		{
			// Out of it, and nothing broke it that was told of (OnSimEvent takes the ice over when something did).
			if (UProceduralMeshComponent* Mesh = Body.Ice.Get())
			{
				Mesh->DestroyComponent();
			}
			It.RemoveCurrent();
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Breaking

void UFrostSubsystem::Break(uint32 Thing, const FVector& At, const FVector& Way, float Hard, const USimSubsystem& Source)
{
	if (!EnsureScene())
	{
		return;
	}
	const FVector Origin = Source.GetWorldOrigin();
	FBreak One;
	One.Way = Way;
	One.Hard = Hard;
	One.Middle = At;
	One.Blow = At - Way * 25.0;
	if (FBody* Body = Bodies.Find(Thing))
	{
		if (Body->Made.IsValid() && Body->Ice.IsValid())
		{
			One.Space = Body->Now;
			One.Old = Body->Ice;
			One.Making = RimWork::Run([Made = Body->Made, Blow = FrostPlace(Body->Now.InverseTransformPosition(One.Blow) * 0.01)]() -> FMade
			{
				FrostCut(*Made, Blow);
				return Made;
			});
			Breaks.Add(MoveTemp(One));
		}
		// (Struck before its ice was even made: only splinters.)
		Bodies.Remove(Thing);
	}
	else
	{
		// A thing: only its own share of the place's ice comes off.
		for (FBlast& Blast : Blasts)
		{
			std::vector<colony::ice::Hit> Hits;
			for (int32 I = Blast.Strikes.Num() - 1; I >= 0; --I)
			{
				if (Blast.Strikes[I].bThing && !Blast.Strikes[I].bPawn && Blast.Strikes[I].Thing == Thing)
				{
					Hits.push_back(Blast.Strikes[I].Hit);
					Blast.Strikes[I].bPawn = true;  // no longer the place's
					Blast.bRemake = true;
				}
			}
			if (Hits.size() < 3 || Blast.Melt > 0.6f || One.Making.IsValid())
			{
				continue;
			}
			One.Space = FTransform(Origin);
			colony::ice::Numbers Numbers = colony::ice::worldNumbers(Thing | 1u);
			Numbers.chunks = 14;
			One.Making = RimWork::Run([Numbers, Site = Blast.Site, Hits = MoveTemp(Hits), Blow = FrostPlace((One.Blow - Origin) * 0.01)]() -> FMade
			{
				FMade Made = MakeShared<FIceMade, ESPMode::ThreadSafe>();
				Made->Shape = colony::ice::pieceOf(Numbers, Site, Hits);
				FrostCut(*Made, Blow);
				return Made;
			});
		}
		if (One.Making.IsValid())
		{
			Breaks.Add(MoveTemp(One));
		}
	}
	// The first splinters go at once, with the crack itself.
	const FVector From = (At - Origin) * 0.01;
	frostbits::Burst(Bits, static_cast<float>(From.X), static_cast<float>(From.Y), static_cast<float>(From.Z), static_cast<float>(Way.X) * 0.5f, static_cast<float>(Way.Y) * 0.5f, 0.15f,
		1.5f + 5.0f * Hard, FMath::RoundToInt32(20.0f + 70.0f * Hard), Luck);
	++Stats.Broken;
}

void UFrostSubsystem::TickBreaks()
{
	const FVector Origin = Bridge->GetWorldOrigin();
	ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld());
	for (int32 I = Breaks.Num() - 1; I >= 0; --I)
	{
		FBreak& One = Breaks[I];
		if (!One.Making.IsReady())
		{
			continue;
		}
		const FMade Made = One.Making.Consume();
		if (UProceduralMeshComponent* Old = One.Old.Get())
		{
			Old->DestroyComponent();
		}
		for (const FIcePiece& Piece : Made->Pieces)
		{
			const FTransform Space(One.Space.GetRotation(), One.Space.TransformPosition(Piece.Middle));
			// Off what it sat on, and on with the blow: hardest where it struck.
			const FVector Middle = Space.GetLocation();
			const FVector Out = FVector(Middle.X - One.Middle.X, Middle.Y - One.Middle.Y, 0.0).GetSafeNormal(1.0, FVector::ZeroVector);
			const float Near = 1.0f / (1.0f + 3.0f * static_cast<float>((Middle - One.Blow).SizeSquared() * 1.0e-4));
			const float Go = One.Hard * 340.0f * Near;
			const FVector Speed = Out * static_cast<double>(70.0f + 160.0f * Near * One.Hard) + One.Way * static_cast<double>(Go * Luck.Between(0.6f, 1.2f)) +
				FVector(0.0, 0.0, static_cast<double>(20.0f + Luck.Between(0.0f, 180.0f) * Near * One.Hard));
			const float Turn = 0.3f + Near;
			const FVector Spin(static_cast<double>(Luck.Between(-5.0f, 5.0f) * Turn), static_cast<double>(Luck.Between(-5.0f, 5.0f) * Turn), static_cast<double>(Luck.Between(-5.0f, 5.0f) * Turn));
			const FVector Metres = (Middle - Origin) * 0.01;
			frostbits::Burst(Bits, static_cast<float>(Metres.X), static_cast<float>(Metres.Y), static_cast<float>(Metres.Z), static_cast<float>(One.Way.X) * 0.6f * One.Hard,
				static_cast<float>(One.Way.Y) * 0.6f * One.Hard, 0.1f, 1.2f + 5.0f * Near * One.Hard, One.Hard > 0.4f ? 7 : 3, Luck);
			if (Pieces.Num() >= FrostMostPieces)
			{
				continue;
			}
			FPieceUp& Up = Pieces.AddDefaulted_GetRef();
			UMaterialInstanceDynamic* Own = nullptr;
			UProceduralMeshComponent* Mesh = Show(nullptr, Piece.Mesh, Own, Space);
			Own->SetScalarParameterValue(TEXT("Clock"), 100.0f);  // full grown
			Up.Mesh = Mesh;
			Up.Material = Own;
			Up.Lasts = Luck.Between(8.0f, 15.0f);
			Up.Speed = Speed;
			// A few of its corners are enough to say how it lies.
			TArray<FVector> Corners;
			const int32 Every = FMath::Max(1, Piece.Mesh.Places.Num() / 90);
			for (int32 V = 0; V < Piece.Mesh.Places.Num(); V += Every)
			{
				Corners.Add(Piece.Mesh.Places[V]);
			}
			Up.Loose = Loose ? Loose->TakeShape(Mesh, Corners, colony::loose::Kind::Glass, Piece.Kg, Speed, Spin) : 0;
			++Stats.Pieces;
		}
		Breaks.RemoveAt(I);
	}
}

void UFrostSubsystem::TickPieces(float Delta)
{
	ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld());
	const colony::Map& Map = Bridge->GetSim()->map();
	const FVector Origin = Bridge->GetWorldOrigin();
	for (int32 I = Pieces.Num() - 1; I >= 0; --I)
	{
		FPieceUp& Piece = Pieces[I];
		const float PieceDelta = Rim3DSlowTime::EffectSeconds(GetWorld(), Piece.Age, Delta);
		Piece.Age += PieceDelta;
		UProceduralMeshComponent* Mesh = Piece.Mesh.Get();
		const float Melt = FMath::Clamp((Piece.Age - Piece.Lasts) / 4.0f, 0.0f, 1.0f);
		if (!Mesh || Melt >= 1.0f)
		{
			if (Loose && Piece.Loose != 0)
			{
				Loose->Release(Piece.Loose);
			}
			if (Mesh)
			{
				Mesh->DestroyComponent();
			}
			Pieces.RemoveAtSwap(I);
			continue;
		}
		if (UMaterialInstanceDynamic* Own = Piece.Material.Get())
		{
			Own->SetScalarParameterValue(TEXT("Melt"), Melt);  // it shrinks to its middle, wet
		}
		if ((!Loose || !Loose->Holds(Piece.Loose)) && PieceDelta > 0.0f)
		{
			// The rule has no room for it: it drops where it is and lies.
			FVector At = Mesh->GetComponentLocation();
			const float Ground = Map.heightAt(static_cast<float>((At.X - Origin.X) * 0.01), static_cast<float>((At.Y - Origin.Y) * 0.01));
			const double Floor = Origin.Z + static_cast<double>(Ground) * 100.0 + 3.0;
			if (At.Z > Floor)
			{
				Piece.Speed.Z -= 981.0 * static_cast<double>(PieceDelta);
				At += Piece.Speed * static_cast<double>(PieceDelta);
				At.Z = FMath::Max(At.Z, Floor);
				Mesh->SetWorldLocation(At);
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Splinters

void UFrostSubsystem::TickBits(const USimSubsystem& Source, float Delta)
{
	const colony::Sim& Sim = *Source.GetSim();
	const colony::Map& Map = Sim.map();
	if (Delta > 0.0f && !Bits.empty())
	{
		const int32 Parts = FMath::Clamp(FMath::CeilToInt32(Delta * 90.0f), 1, 8);
		const auto Ground = [&Map](float X, float Y)
		{
			return Map.heightAt(FMath::Clamp(X, 0.0f, static_cast<float>(Map.width()) - 0.01f), FMath::Clamp(Y, 0.0f, static_cast<float>(Map.height()) - 0.01f));
		};
		// Who stands near, and every block the wind had about it.
		struct FNear
		{
			float X = 0.0f, Y = 0.0f, Low = 0.0f, High = 0.0f;
		};
		TArray<FNear, TInlineAllocator<16>> Near;
		if (!Blasts.IsEmpty())
		{
			const colony::ice::Place& Site = Blasts.Last().Site;
			const float Half = 0.5f * Site.step * static_cast<float>(Site.net);
			for (const colony::ThingView& View : Source.GetCurrentSnapshot().things)
			{
				if (View.category == colony::ThingCategory::Pawn && !View.dead && !View.downed && FMath::Abs(View.x - Site.x - Half) < Half && FMath::Abs(View.y - Site.y - Half) < Half && Near.Num() < 16)
				{
					Near.Add({View.x, View.y, View.z, View.z + 1.7f});
				}
			}
		}
		const auto Solid = [this, &Near, &Map](float X, float Y, float Z)
		{
			for (const FNear& One : Near)
			{
				if (FMath::Square(X - One.X) + FMath::Square(Y - One.Y) < 0.045f && Z > One.Low && Z < One.High)
				{
					return true;
				}
			}
			const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), 0};
			if (!Map.inBounds(Cell))
			{
				return false;
			}
			// Only cells with something in them are asked about closely.
			if (Map.obstacleDm(Cell) == 0 && Map.roof(Cell) == colony::Roof::None)
			{
				return false;
			}
			for (const FBlast& Blast : Blasts)
			{
				for (const colony::FireBlock& Block : Blast.Site.blocks)
				{
					if (Z < Block.zMin || Z > Block.zMax)
					{
						continue;
					}
					bool bIn = Block.corners > 2;
					for (size_t C = 0; bIn && C < Block.corners; ++C)
					{
						const size_t N = (C + 1) % Block.corners;
						bIn = (Block.x[N] - Block.x[C]) * (Y - Block.y[C]) - (Block.y[N] - Block.y[C]) * (X - Block.x[C]) >= 0.0f;
					}
					if (bIn)
					{
						return true;
					}
				}
			}
			return false;
		};
		for (int32 I = 0; I < Parts; ++I)
		{
			frostbits::Step(Bits, FMath::Min(Delta, 0.12f) / static_cast<float>(Parts), Ground, Solid, Luck);
		}
	}
	Stats.MostBits = FMath::Max(Stats.MostBits, static_cast<int32>(Bits.size()));
	const FVector Origin = Source.GetWorldOrigin();
	TArray<FTransform> Places[FrostBitShapes];
	for (const frostbits::FBit& Bit : Bits)
	{
		TArray<FTransform>& Into = Places[Bit.Shape % FrostBitShapes];
		if (Into.Num() >= FrostEachShape)
		{
			continue;
		}
		const double Left = 0.3 + 0.7 * static_cast<double>(frostbits::Left(Bit));
		const FVector Speed(Bit.VX, Bit.VY, Bit.VZ);
		const double Fast = Bit.bLies ? 0.0 : Speed.Size();
		// While it goes too fast to be seen turning it is a streak along its way, as the eye sees it.
		const double Streak = FMath::SmoothStep(9.0, 22.0, Fast);
		const FQuat Own(FVector(Bit.AX, Bit.AY, Bit.AZ), static_cast<double>(Bit.Turn));
		const FQuat Along = FQuat::FindBetweenNormals(FVector::ForwardVector, Fast > 0.1 ? Speed / Fast : FVector::ForwardVector);
		const double Long = static_cast<double>(Bit.Size) * 100.0 * Left;
		const double Wide = Long * static_cast<double>(Bit.Slim);
		Into.Emplace(FQuat::Slerp(Own, Along, Streak), Origin + FVector(Bit.X, Bit.Y, Bit.Z) * 100.0,
			FVector(Long + Streak * Fast * 0.35, FMath::Lerp(Wide, Wide * 0.55, Streak), FMath::Lerp(Wide, Wide * 0.55, Streak)) / static_cast<double>(FrostBitHalf));
	}
	for (int32 Which = 0; Which < BitMeshes.Num(); ++Which)
	{
		UInstancedStaticMeshComponent* Mesh = BitMeshes[Which];
		const bool bAny = !Bits.empty();
		if (!Mesh || (!bAny && !Mesh->IsVisible()))
		{
			continue;
		}
		// Always the same number, the unused ones shrunk to nothing: instances are only ever moved.
		const FTransform None(FQuat::Identity, bAny ? Origin + FVector(Bits.front().X, Bits.front().Y, Bits.front().Z) * 100.0 : Origin, FVector::ZeroVector);
		while (Places[Which].Num() < FrostEachShape)
		{
			Places[Which].Add(None);
		}
		if (Mesh->GetInstanceCount() != FrostEachShape)
		{
			Mesh->ClearInstances();
			Mesh->AddInstances(Places[Which], false, true);
		}
		else
		{
			Mesh->BatchUpdateInstancesTransforms(0, Places[Which], true, true, true);
		}
		Mesh->SetVisibility(bAny);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// What happens

void UFrostSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (Event.type != colony::EventType::Spell || !Source || !Source->GetSim())
	{
		return;
	}
	const bool bFrozen = Event.message == "frozen";
	const bool bShatter = Event.message == "shatter";
	const bool bThaw = Event.message == "thaw";
	if (!bFrozen && !bShatter && !bThaw)
	{
		return;
	}
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	const uint32 Thing = FrostId(Event.target);
	const bool bBody = Bodies.Contains(Thing);
	if (bShatter || (bThaw && bBody))
	{
		// Whose blow it was says which way the pieces go; none known: every way.
		FVector Way = FVector::ZeroVector;
		const colony::ThingView* By = Event.thing != colony::kNoEntity ? Source->GetCurrentSnapshot().find(Event.thing) : nullptr;
		if (bShatter && By)
		{
			Way = FVector(static_cast<double>(Event.x - By->x), static_cast<double>(Event.y - By->y), 0.0).GetSafeNormal();
		}
		const float Hard = bThaw ? 0.12f : FMath::Clamp(0.45f + Event.amount / 40.0f, 0.45f, 1.5f);
		Break(Thing, bBody ? At : At + FVector(0.0, 0.0, 45.0), Way, Hard, *Source);
	}
	if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
	{
		Sounds->PlayCue(bFrozen ? TEXT("Spell_IceForm") : bShatter ? TEXT("Spell_IceBreak") : TEXT("Spell_IceCrack"), At);
	}
}
