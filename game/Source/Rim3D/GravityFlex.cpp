#include "GravityFlex.h"

#include "Async/ParallelFor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"

#include "BuildingSubsystem.h"
#include "IsmDiff.h"
#include "RoofLookSubsystem.h"
#include "SimSubsystem.h"
#include "WallKitSubsystem.h"

#include "ColonySim/Gravity.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

namespace
{
	constexpr float FlexLookSeconds = 0.25f;    // how often it asks again what stands near and what that bears
	constexpr double FlexLeastCm = 0.05;        // less than this isn't worth writing
	constexpr double FlexTouchedCm = 0.01;      // off by more than this: somebody else moved it
	constexpr int32 FlexRoofPoints = 160000;    // corners of roofs in one frame, at most

	bool FlexSame(const FTransform& A, const FTransform& B)
	{
		return A.GetTranslation().Equals(B.GetTranslation(), FlexTouchedCm) && A.GetRotation().Equals(B.GetRotation(), 1.0e-4) && A.GetScale3D().Equals(B.GetScale3D(), 1.0e-3);
	}

	bool FlexNear(const FBoxSphereBounds& Bounds, const FVector& Origin, const TArray<FGravityPuller>& Pullers)
	{
		for (const FGravityPuller& Puller : Pullers)
		{
			const FVector At = Origin + FVector(Puller.Well.x, Puller.Well.y, Puller.Well.z) * 100.0;
			if (Bounds.GetBox().ComputeSquaredDistanceToPoint(At) < FMath::Square(static_cast<double>(Puller.Well.reach) * 100.0))
			{
				return true;
			}
		}
		return false;
	}

	/** All of them together at a stiff piece, metres. */
	colony::gravity::Lean FlexLean(const TArray<FGravityPuller>& Pullers, float Soft, float Limber, float X, float Y, float Low, float High, float Foot)
	{
		colony::gravity::Lean Sum;
		for (const FGravityPuller& Puller : Pullers)
		{
			const colony::gravity::Lean One = colony::gravity::leanOf(Puller.Well, Puller.Strong, Soft, Limber, X, Y, Low, High, Foot, Puller.Seconds);
			Sum.by.x += One.by.x;
			Sum.by.y += One.by.y;
			Sum.by.z += One.by.z;
			Sum.tiltX += One.tiltX;
			Sum.tiltY += One.tiltY;
		}
		return Sum;
	}
}

void FGravityFlex::Step(UWorld& World, const USimSubsystem& Source, const TArray<FGravityPuller>& Pullers, float Delta, int32 Budget)
{
	if (Pullers.IsEmpty())
	{
		if (IsBusy())
		{
			PutBack();
		}
		return;
	}
	LookIn -= Delta;
	if (LookIn <= 0.0f)
	{
		LookIn = FlexLookSeconds;
		Stuffs.Reset();
		Look(World, Source, Pullers);
		LookAtRoofs(World, Source, Pullers);
	}
	Bend(Source, Pullers, Budget);
	BendRoofs(Source, Pullers);
}

void FGravityFlex::Look(UWorld& World, const USimSubsystem& Source, const TArray<FGravityPuller>& Pullers)
{
	const colony::Sim& Sim = *Source.GetSim();
	const colony::Map& Map = Sim.map();
	const FVector Origin = Source.GetWorldOrigin();
	TArray<FIsmDiff::FHeld> Held;
	if (UWallKitSubsystem* Kits = World.GetSubsystem<UWallKitSubsystem>())
	{
		Kits->GatherHeld(Held);
	}
	if (UBuildingSubsystem* Buildings = World.GetSubsystem<UBuildingSubsystem>())
	{
		Buildings->GatherHeld(Held);
	}
	for (const FIsmDiff::FHeld& One : Held)
	{
		UInstancedStaticMeshComponent* Component = One.Component;
		const UStaticMesh* Mesh = Component ? Component->GetStaticMesh() : nullptr;
		if (!Mesh || Component->GetInstanceCount() == 0)
		{
			continue;
		}
		FGroup* Group = Groups.FindByPredicate([Component](const FGroup& Known) { return Known.Component.Get() == Component; });
		if (!Group && !FlexNear(Component->Bounds, Origin, Pullers))
		{
			continue;
		}
		if (!Group)
		{
			Group = &Groups.AddDefaulted_GetRef();
			Group->Component = Component;
		}
		// Those that lean already keep what is known of them; new ones, and those that were laid again, are looked at afresh.
		TMap<int32, int32> Known;
		for (int32 I = 0; I < Group->Pieces.Num(); ++I)
		{
			Known.Add(Group->Pieces[I].Id.Id, I);
		}
		TArray<FPrimitiveInstanceId> Ids;
		One.Diff->GetIds(Ids);
		TArray<FPiece> Next;
		const FBoxSphereBounds Shape = Mesh->GetBounds();
		const FTransform Frame = Component->GetComponentTransform();
		for (const FPrimitiveInstanceId Id : Ids)
		{
			const int32 Index = Component->GetInstanceIndexForId(Id);
			FTransform Now;
			if (Index == INDEX_NONE || !Component->GetInstanceTransform(Index, Now, false))
			{
				continue;
			}
			if (const int32* Old = Known.Find(Id.Id); Old && Group->Pieces[*Old].bMoved && FlexSame(Now, Group->Pieces[*Old].Last))
			{
				Next.Add(Group->Pieces[*Old]);
				continue;
			}
			const FTransform Placed = Now * Frame;
			const FVector Middle = Placed.TransformPosition(Shape.Origin);
			const FVector Metres = (Middle - Origin) * 0.01;
			const FGravityPuller* Pulls = Pullers.FindByPredicate([&Metres](const FGravityPuller& Puller)
			{
				return FVector2D::DistSquared(FVector2D(Metres), FVector2D(Puller.Well.x, Puller.Well.y)) < FMath::Square(static_cast<double>(Puller.Well.reach));
			});
			if (!Pulls)
			{
				continue;
			}
			const int32 Up = FMath::FloorToInt32((Metres.Z + 0.05 - static_cast<double>(Pulls->Well.floor)) / static_cast<double>(colony::Map::kLevelHeightM));
			const colony::CellPos Cell{FMath::FloorToInt32(Metres.X), FMath::FloorToInt32(Metres.Y), FMath::Clamp(Pulls->Well.level + Up, 0, colony::Map::kLevels - 1)};
			const colony::Entity Thing = Map.inBounds(Cell) ? Map.buildingAt(Cell) : colony::kNoEntity;
			if (Thing == colony::kNoEntity)
			{
				continue;
			}
			const FVector Half = Shape.BoxExtent * Placed.GetScale3D().GetAbs();
			const FQuat Turn = Placed.GetRotation();
			const double Tall = FMath::Abs(Turn.GetAxisX().Z) * Half.X + FMath::Abs(Turn.GetAxisY().Z) * Half.Y + FMath::Abs(Turn.GetAxisZ().Z) * Half.Z;
			FPiece& Piece = Next.AddDefaulted_GetRef();
			Piece.Id = Id;
			Piece.Rest = Now;
			Piece.Last = Now;
			Piece.Thing = Thing;
			Piece.Middle = Middle;
			Piece.Low = static_cast<float>(Metres.Z - Tall * 0.01);
			Piece.High = static_cast<float>(Metres.Z + Tall * 0.01);
			// Of the storey it pulls in: what stands on an upper floor leans with the wall under it.
			Piece.Foot = Map.heightAt(static_cast<float>(Metres.X), static_cast<float>(Metres.Y), FMath::Min(Cell.level, Pulls->Well.level));
		}
		Group->Pieces = MoveTemp(Next);
	}
	Groups.RemoveAllSwap([](const FGroup& Group) { return !Group.Component.IsValid() || Group.Pieces.IsEmpty(); });
	// What each of them bears, asked once for all its pieces.
	for (const FGroup& Group : Groups)
	{
		for (const FPiece& Piece : Group.Pieces)
		{
			const uint32 Key = static_cast<uint32>(entt::to_integral(Piece.Thing));
			if (!Stuffs.Contains(Key))
			{
				FStuff& Stuff = Stuffs.Add(Key);
				Stuff.Soft = Sim.gravity().softOf(Piece.Thing);
				Stuff.Limber = Sim.gravity().limberOf(Piece.Thing);
				Stuff.Strain = Sim.gravity().strainOf(Piece.Thing);
			}
		}
	}
}

void FGravityFlex::Bend(const USimSubsystem& Source, const TArray<FGravityPuller>& Pullers, int32 Budget)
{
	const FVector Origin = Source.GetWorldOrigin();
	Stats.Pieces = 0;
	int32 Written = 0;
	for (FGroup& Group : Groups)
	{
		UInstancedStaticMeshComponent* Component = Group.Component.Get();
		if (!Component)
		{
			continue;
		}
		const FTransform Frame = Component->GetComponentTransform();
		for (FPiece& Piece : Group.Pieces)
		{
			const FStuff* Stuff = Stuffs.Find(static_cast<uint32>(entt::to_integral(Piece.Thing)));
			if (!Stuff || Stuff->Soft <= 0.0f || Written >= Budget)
			{
				continue;
			}
			const FVector Metres = (Piece.Middle - Origin) * 0.01;
			const colony::gravity::Lean Lean = FlexLean(Pullers, Stuff->Soft, Stuff->Limber, static_cast<float>(Metres.X), static_cast<float>(Metres.Y), Piece.Low, Piece.High, Piece.Foot);
			const FVector By = FVector(Lean.by.x, Lean.by.y, Lean.by.z) * 100.0;
			if (!Piece.bMoved && By.SizeSquared() < FMath::Square(FlexLeastCm))
			{
				continue;
			}
			const int32 Index = Component->GetInstanceIndexForId(Piece.Id);
			FTransform Now;
			if (Index == INDEX_NONE || !Component->GetInstanceTransform(Index, Now, false) || !FlexSame(Now, Piece.Last))
			{
				Piece.bMoved = false;  // gone, or laid afresh: the next look sees it
				Piece.Last = Piece.Rest;
				continue;
			}
			const FTransform Placed = Piece.Rest * Frame;
			const FQuat Tilt = FQuat::FindBetweenVectors(FVector::UpVector, FVector(Lean.tiltX, Lean.tiltY, 1.0));
			const FVector To = Piece.Middle + By + Tilt.RotateVector(Placed.GetTranslation() - Piece.Middle);
			const FTransform Leant = FTransform((Tilt * Placed.GetRotation()).GetNormalized(), To, Placed.GetScale3D()).GetRelativeTransform(Frame);
			Component->UpdateInstanceTransform(Index, Leant, false, true, false);
			// Read back: what was kept is what it is compared with.
			Component->GetInstanceTransform(Index, Piece.Last, false);
			Piece.bMoved = true;
			++Written;
			Stats.FarthestCm = FMath::Max(Stats.FarthestCm, static_cast<float>(By.Size()));
		}
	}
	Stats.Pieces = Written;
	Stats.MostPieces = FMath::Max(Stats.MostPieces, Written);
}

void FGravityFlex::LookAtRoofs(UWorld& World, const USimSubsystem& Source, const TArray<FGravityPuller>& Pullers)
{
	const URoofLookSubsystem* Look = World.GetSubsystem<URoofLookSubsystem>();
	if (!Look)
	{
		return;
	}
	const colony::Sim& Sim = *Source.GetSim();
	const colony::Map& Map = Sim.map();
	const FVector Origin = Source.GetWorldOrigin();
	for (const URoofLookSubsystem::FMade& Made : Look->GetMade())
	{
		UProceduralMeshComponent* Mesh = Made.Mesh.Get();
		if (!Mesh || Mesh->GetNumSections() == 0)
		{
			continue;
		}
		FRoof* Roof = Roofs.FindByPredicate([Mesh](const FRoof& Known) { return Known.Component.Get() == Mesh; });
		if (Roof && Roof->Serial != Made.Serial)
		{
			// Laid again with new corners: those are where it stands.
			Roof->Rest.Reset();
			Roof->bMoved = false;
		}
		if (!Roof)
		{
			if (!FlexNear(Mesh->Bounds, Origin, Pullers))
			{
				continue;
			}
			Roof = &Roofs.AddDefaulted_GetRef();
			Roof->Component = Mesh;
		}
		Roof->Serial = Made.Serial;
		if (Roof->Rest.IsEmpty())
		{
			for (int32 S = 0; S < Mesh->GetNumSections(); ++S)
			{
				TArray<FVector>& Points = Roof->Rest.AddDefaulted_GetRef();
				if (const FProcMeshSection* Section = Mesh->GetProcMeshSection(S))
				{
					Points.Reserve(Section->ProcVertexBuffer.Num());
					for (const FProcMeshVertex& Vertex : Section->ProcVertexBuffer)
					{
						Points.Add(Vertex.Position);
					}
				}
			}
		}
		// One softness for the whole of it, or it would tear between two squares: what its squares near by bear, and it goes with the walls
		// it lies on, a little farther than they do.
		const FBox Box = Mesh->Bounds.GetBox();
		float Softs = 0.0f;
		float Walls = 0.0f;
		int32 Squares = 0;
		int32 WallCount = 0;
		int32 Level = Pullers[0].Well.level;
		for (const FGravityPuller& Puller : Pullers)
		{
			const int32 Out = FMath::CeilToInt32(FMath::Min(Puller.Well.reach, 9.0f));
			const int32 MidX = FMath::FloorToInt32(Puller.Well.x);
			const int32 MidY = FMath::FloorToInt32(Puller.Well.y);
			const FVector Low = (Box.Min - Origin) * 0.01;
			const FVector High = (Box.Max - Origin) * 0.01;
			Level = Puller.Well.level;
			for (int32 Y = FMath::Max(MidY - Out, FMath::FloorToInt32(Low.Y)); Y <= FMath::Min(MidY + Out, FMath::FloorToInt32(High.Y)); ++Y)
			{
				for (int32 X = FMath::Max(MidX - Out, FMath::FloorToInt32(Low.X)); X <= FMath::Min(MidX + Out, FMath::FloorToInt32(High.X)); ++X)
				{
					const colony::CellPos Cell{X, Y, Puller.Well.level};
					if (const float Soft = Sim.gravity().softOfRoof(Cell); Soft > 0.0f)
					{
						Softs += Soft;
						++Squares;
					}
					if (const colony::Entity Wall = Map.inBounds(Cell) ? Map.buildingAt(Cell) : colony::kNoEntity; Wall != colony::kNoEntity && Map.obstacleDm(Cell) >= 18)
					{
						Walls += Sim.gravity().limberOf(Wall) * Sim.gravity().softOf(Wall);
						++WallCount;
					}
				}
			}
		}
		Roof->Soft = Squares > 0 ? Softs / static_cast<float>(Squares) : 0.0f;
		const float Free = Sim.gravity().rules().limberWood;
		const float Under = WallCount > 0 && Roof->Soft > 0.0f ? Walls / static_cast<float>(WallCount) / Roof->Soft : Free;
		Roof->Limber = FMath::Lerp(FMath::Min(Under, Free), Free, 0.35f);
		const FVector Middle = (Box.GetCenter() - Origin) * 0.01;
		Roof->Foot = Map.heightAt(FMath::Clamp(static_cast<float>(Middle.X), 0.5f, static_cast<float>(Map.width()) - 0.5f),
			FMath::Clamp(static_cast<float>(Middle.Y), 0.5f, static_cast<float>(Map.height()) - 0.5f), Level);
	}
	Roofs.RemoveAllSwap([](const FRoof& Roof) { return !Roof.Component.IsValid(); });
}

void FGravityFlex::BendRoofs(const USimSubsystem& Source, const TArray<FGravityPuller>& Pullers)
{
	const FVector Origin = Source.GetWorldOrigin();
	Stats.RoofPoints = 0;
	TArray<FVector> Points;
	const TArray<FVector> NoVectors;
	const TArray<FVector2D> NoUVs;
	const TArray<FColor> NoColors;
	const TArray<FProcMeshTangent> NoTangents;
	for (FRoof& Roof : Roofs)
	{
		UProceduralMeshComponent* Mesh = Roof.Component.Get();
		if (!Mesh || Mesh->GetNumSections() != Roof.Rest.Num())
		{
			continue;
		}
		const FTransform Frame = Mesh->GetComponentTransform();
		for (int32 S = 0; S < Roof.Rest.Num(); ++S)
		{
			const TArray<FVector>& Rest = Roof.Rest[S];
			const FProcMeshSection* Section = Mesh->GetProcMeshSection(S);
			if (!Section || Section->ProcVertexBuffer.Num() != Rest.Num() || Rest.IsEmpty() || Stats.RoofPoints + Rest.Num() > FlexRoofPoints)
			{
				continue;  // laid again this frame: the next look sees it
			}
			Points.SetNumUninitialized(Rest.Num());
			ParallelFor(Rest.Num(), [&Points, &Rest, &Frame, &Origin, &Pullers, &Roof](int32 I)
			{
				const FVector Metres = (Frame.TransformPosition(Rest[I]) - Origin) * 0.01;
				FVector By = FVector::ZeroVector;
				for (const FGravityPuller& Puller : Pullers)
				{
					const colony::gravity::Bend Bend = colony::gravity::bendAt(Puller.Well, Puller.Strong, Roof.Soft, Roof.Limber, static_cast<float>(Metres.X), static_cast<float>(Metres.Y),
						static_cast<float>(Metres.Z), Roof.Foot, Puller.Seconds);
					By += FVector(Bend.x, Bend.y, Bend.z) * 100.0;
				}
				Points[I] = Rest[I] + Frame.InverseTransformVector(By);
			}, Rest.Num() < 4096 ? EParallelForFlags::ForceSingleThread : EParallelForFlags::None);
			Mesh->UpdateMeshSection(S, Points, NoVectors, NoUVs, NoColors, NoTangents);
			Stats.RoofPoints += Rest.Num();
			Roof.bMoved = true;
		}
	}
}

void FGravityFlex::PutBack(FGroup& Group)
{
	UInstancedStaticMeshComponent* Component = Group.Component.Get();
	if (!Component)
	{
		return;
	}
	for (FPiece& Piece : Group.Pieces)
	{
		const int32 Index = Piece.bMoved ? Component->GetInstanceIndexForId(Piece.Id) : INDEX_NONE;
		FTransform Now;
		if (Index != INDEX_NONE && Component->GetInstanceTransform(Index, Now, false) && FlexSame(Now, Piece.Last))
		{
			Component->UpdateInstanceTransform(Index, Piece.Rest, false, true, false);
		}
		Piece.bMoved = false;
	}
}

void FGravityFlex::PutBack(FRoof& Roof)
{
	UProceduralMeshComponent* Mesh = Roof.Component.Get();
	if (!Mesh || !Roof.bMoved || Mesh->GetNumSections() != Roof.Rest.Num())
	{
		return;
	}
	for (int32 S = 0; S < Roof.Rest.Num(); ++S)
	{
		if (const FProcMeshSection* Section = Mesh->GetProcMeshSection(S); Section && Section->ProcVertexBuffer.Num() == Roof.Rest[S].Num())
		{
			Mesh->UpdateMeshSection(S, Roof.Rest[S], TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>());
		}
	}
	Roof.bMoved = false;
}

void FGravityFlex::PutBack()
{
	for (FGroup& Group : Groups)
	{
		PutBack(Group);
	}
	for (FRoof& Roof : Roofs)
	{
		PutBack(Roof);
	}
	Forget();
}

void FGravityFlex::Forget()
{
	Groups.Reset();
	Roofs.Reset();
	Stuffs.Reset();
	LookIn = 0.0f;
	Stats.Pieces = 0;
	Stats.RoofPoints = 0;
}

bool FGravityFlex::PickStrained(float Least, FRandomStream& Random, FVector& OutWorld, float& OutStrain, colony::Entity& OutThing) const
{
	int32 Seen = 0;
	for (const FGroup& Group : Groups)
	{
		for (const FPiece& Piece : Group.Pieces)
		{
			const FStuff* Stuff = Stuffs.Find(static_cast<uint32>(entt::to_integral(Piece.Thing)));
			if (Stuff && Stuff->Strain >= Least && Random.RandHelper(++Seen) == 0)
			{
				OutWorld = Piece.Middle;
				OutStrain = Stuff->Strain;
				OutThing = Piece.Thing;
			}
		}
	}
	return Seen > 0;
}
