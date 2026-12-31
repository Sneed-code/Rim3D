#include "SpellSightSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/MeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "BuildingSubsystem.h"
#include "InsectLairSubsystem.h"
#include "MindArtData.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Fighters.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	constexpr int32 SpellSightMostGhosts = 96;

	/** Whether the dark got to a cell. */
	bool SpellSightHolds(const colony::DarkZoneView& Zone, int32 X, int32 Y)
	{
		const int32 Wide = 2 * Zone.half + 1;
		const int32 Column = X - FMath::FloorToInt32(Zone.x) + Zone.half;
		const int32 Row = Y - FMath::FloorToInt32(Zone.y) + Zone.half;
		const size_t At = static_cast<size_t>(FMath::Max(Row * Wide + Column, 0));
		return Column >= 0 && Row >= 0 && Column < Wide && Row < Wide && At < Zone.cells.size() && Zone.cells[At] != 0;
	}

	/** Whether any of it stands in the dark, or for a wall right at it. */
	bool SpellSightInside(const colony::DarkZoneView& Zone, const colony::ThingView& View)
	{
		const bool bBuilt = View.category == colony::ThingCategory::Building;
		const float Reach = Zone.radius + (bBuilt ? 0.5f * static_cast<float>(FMath::Max(View.sizeX, View.sizeY)) : 0.4f);
		if (View.level != Zone.level || FMath::Square(View.x - Zone.x) + FMath::Square(View.y - Zone.y) > Reach * Reach)
		{
			return false;
		}
		if (!bBuilt)
		{
			return SpellSightHolds(Zone, FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y));
		}
		const int32 FromX = FMath::FloorToInt32(View.x - 0.5f * static_cast<float>(View.sizeX)) - 1;
		const int32 FromY = FMath::FloorToInt32(View.y - 0.5f * static_cast<float>(View.sizeY)) - 1;
		for (int32 Y = FromY; Y <= FromY + View.sizeY + 1; ++Y)
		{
			for (int32 X = FromX; X <= FromX + View.sizeX + 1; ++X)
			{
				if (SpellSightHolds(Zone, X, Y))
				{
					return true;
				}
			}
		}
		return false;
	}
}

bool USpellSightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId USpellSightSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USpellSightSubsystem, STATGROUP_Tickables);
}

void USpellSightSubsystem::Deinitialize()
{
	Clear(true);
	Ghosts.Reset();
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Picture = nullptr;
	Super::Deinitialize();
}

bool USpellSightSubsystem::EnsureScene()
{
	if (Holder)
	{
		return Picture != nullptr;
	}
	if (!bArtTried)
	{
		bArtTried = true;
		Outline = LoadObject<UMaterialInterface>(nullptr, MindArtData::MawOutlineMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Outline)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step mind-art): nobody is outlined in a starless maw"), MindArtData::MawOutlineMaterial);
		}
	}
	if (!Outline)
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("SpellSightRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	UInsectLairSubsystem::KeepWithLair(Holder);
	Picture = NewObject<UPostProcessComponent>(Holder);
	Picture->bUnbound = true;
	Picture->bEnabled = false;
	Picture->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, Outline.Get()));
	Picture->SetupAttachment(Root);
	Picture->RegisterComponent();
	return true;
}

void USpellSightSubsystem::Mark(UPrimitiveComponent* Part, int32 Stencil)
{
	if (!Part)
	{
		return;
	}
	FWas* Was = Marks.Find(Part);
	if (!Was)
	{
		Was = &Marks.Add(Part);
		Was->bDrawn = Part->bRenderCustomDepth;
		Was->Stencil = Part->CustomDepthStencilValue;
	}
	Was->Seen = GFrameCounter;
	if (!Part->bRenderCustomDepth)
	{
		Part->SetRenderCustomDepth(true);
	}
	// What an aim marks this moment keeps the aim's colour.
	if (Part->CustomDepthStencilValue != Stencil && !(Part->CustomDepthStencilValue >= MindArtData::StencilCan && Part->CustomDepthStencilValue <= MindArtData::StencilTarget))
	{
		Part->SetCustomDepthStencilValue(Stencil);
	}
}

void USpellSightSubsystem::MarkActor(const AActor* Actor, int32 Stencil)
{
	TArray<UMeshComponent*> Parts;
	Actor->GetComponents<UMeshComponent>(Parts, true);
	for (UMeshComponent* Part : Parts)
	{
		if (Part && Part->IsVisible())
		{
			Mark(Part, Stencil);
		}
	}
}

void USpellSightSubsystem::Clear(bool bAll)
{
	for (auto It = Marks.CreateIterator(); It; ++It)
	{
		if (bAll || It.Value().Seen != GFrameCounter)
		{
			if (UPrimitiveComponent* Part = It.Key().Get())
			{
				Part->SetRenderCustomDepth(It.Value().bDrawn);
				Part->SetCustomDepthStencilValue(It.Value().Stencil);
			}
			It.RemoveCurrent();
		}
	}
}

void USpellSightSubsystem::MarkInside(const USimSubsystem& Source)
{
	const colony::Snapshot& Now = Source.GetCurrentSnapshot();
	TArray<const colony::DarkZoneView*, TInlineAllocator<4>> Own;
	for (const colony::DarkZoneView& Zone : Now.darkZones)
	{
		if (Source.GetSim()->fighters().sideOf(Zone.caster) == colony::kPlayerFaction)
		{
			Own.Add(&Zone);
		}
	}
	if (Own.IsEmpty() || !EnsureScene())
	{
		return;
	}
	People = 0;
	Built = 0;
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	TArray<TPair<UInstancedStaticMeshComponent*, int32>> Drawn;
	for (const colony::ThingView& View : Now.things)
	{
		if (View.category == colony::ThingCategory::Item || !Own.ContainsByPredicate([&View](const colony::DarkZoneView* Zone) { return SpellSightInside(*Zone, View); }))
		{
			continue;
		}
		if (View.category == colony::ThingCategory::Pawn)
		{
			const AActor* Actor = Pawns ? Pawns->FindPawn(View.id) : nullptr;
			const bool bAnimal = !Actor;
			if (!Actor && Animals)
			{
				Actor = Animals->FindAnimal(View.id);
			}
			if (!Actor || View.dead)
			{
				continue;
			}
			const bool bFriend = View.ally || (View.faction == colony::kPlayerFaction && View.animalMode == 0);
			const bool bCalm = bAnimal && View.animalMode == 0 && !View.fighting;
			MarkActor(Actor, bFriend ? MindArtData::StencilFriend : bCalm ? MindArtData::StencilCalm : MindArtData::StencilFoe);
			++People;
			continue;
		}
		if (!Buildings || GhostsUsed >= SpellSightMostGhosts)
		{
			continue;
		}
		Drawn.Reset();
		Buildings->FindDrawn(View, Drawn);
		Built += Drawn.IsEmpty() ? 0 : 1;
		for (const TPair<UInstancedStaticMeshComponent*, int32>& Piece : Drawn)
		{
			FTransform At;
			if (GhostsUsed >= SpellSightMostGhosts || !Piece.Key || !Piece.Key->GetInstanceTransform(Piece.Value, At, true))
			{
				continue;
			}
			if (!Ghosts.IsValidIndex(GhostsUsed))
			{
				UStaticMeshComponent* Fresh = NewObject<UStaticMeshComponent>(Holder);
				Fresh->SetMobility(EComponentMobility::Movable);
				Fresh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Fresh->SetGenerateOverlapEvents(false);
				Fresh->SetCanEverAffectNavigation(false);
				Fresh->SetCastShadow(false);
				Fresh->SetRenderInMainPass(false);
				Fresh->SetRenderCustomDepth(true);
				Fresh->SetCustomDepthStencilValue(MindArtData::StencilBuilt);
				Fresh->SetupAttachment(Holder->GetRootComponent());
				Fresh->RegisterComponent();
				Ghosts.Add(Fresh);
			}
			UStaticMeshComponent* Ghost = Ghosts[GhostsUsed++];
			if (Ghost->GetStaticMesh() != Piece.Key->GetStaticMesh())
			{
				Ghost->SetStaticMesh(Piece.Key->GetStaticMesh());
			}
			Ghost->SetWorldTransform(At);
			Ghost->SetVisibility(true);
		}
	}
}

void USpellSightSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	const int32 GhostsWere = GhostsUsed;
	GhostsUsed = 0;
	if (Source && Source->GetSim() && !Source->GetCurrentSnapshot().darkZones.empty())
	{
		MarkInside(*Source);
	}
	Clear(false);
	for (int32 I = GhostsUsed; I < FMath::Min(GhostsWere, Ghosts.Num()); ++I)
	{
		if (Ghosts[I])
		{
			Ghosts[I]->SetVisibility(false);
		}
	}
	if (Picture)
	{
		Picture->bEnabled = !Marks.IsEmpty() || GhostsUsed > 0;
	}
}
