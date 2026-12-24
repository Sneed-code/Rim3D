// The worn half of UClothSubsystem (docs/design/cloth.md "Worn"): which garments move and which show their damage, how the bodies carry
// them, and what shots, blasts and passing vehicles do to all cloth.

#include "ClothSubsystem.h"

#include "Animation/MorphTarget.h"
#include "ColonySim/ClothMarks.h"
#include "ColonySim/ClothText.h"
#include "ColonySim/ClothVec.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Unclip.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Containers/StaticArray.h"
#include "HAL/IConsoleManager.h"
#include "RHI.h"
#include "ReferenceSkeleton.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "TextureResource.h"

#include "BloodSubsystem.h"
#include "ClothShared.h"
#include "MakeHumanArt.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SkinBlood.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogClothWorn, Log, All);

namespace
{
	TAutoConsoleVariable<float> GClothWornMs(
		TEXT("Cloth.WornMs"), 3.0f, TEXT("All simulated cloth may take this many milliseconds a frame (beside the game, on other cores): past that fewer garments move."), ECVF_Default);

	/** Seconds a garment takes to go live or back. */
	constexpr float ClothWornEase = 0.5f;
	/** Past this many metres from the camera clothes move at half the steps. */
	constexpr float ClothWornFine = 4.5f;
	/** The most shells that move with Gfx.ClothWorn at Low: two or three people's clothes. */
	constexpr float ClothWornFew = 12.0f;
	/** Holes, burns and wear are drawn on people within so many metres. */
	constexpr float ClothMarkedNear = 20.0f;
	/** Bodies whose garments are remembered; those not worn for a minute go first. */
	constexpr int32 ClothWornKept = 160;
	/** Blasts are over after so many seconds. */
	constexpr float ClothBlastSeconds = 0.9f;
	/** A blast's air at its middle, m/s, for each metre of its radius. */
	constexpr float ClothBlastAir = 7.0f;

	colony::cloth::Vec ClothWornMetres(const FVector& At)
	{
		return {static_cast<float>(At.X * 0.01), static_cast<float>(At.Y * 0.01), static_cast<float>(At.Z * 0.01)};
	}

	float ClothWornNumber(const UMeshComponent& Mesh, int32 Index)
	{
		const TArray<float>& Custom = Mesh.GetCustomPrimitiveData().Data;
		return Custom.IsValidIndex(Index) ? Custom[Index] : 0.0f;
	}

	/** The unworn body the garment's bones make, with the limb each bone belongs to (tools/cloth/people.py has the same). */
	colony::cloth::WornBody ClothWornBody(const FReferenceSkeleton& Ref)
	{
		colony::cloth::WornBody Out;
		TArray<FTransform> Stands;
		Stands.SetNum(Ref.GetNum());
		Out.part.assign(static_cast<size_t>(Ref.GetNum()), static_cast<int8_t>(-1));
		const auto At = [&Ref, &Stands](const TCHAR* Name)
		{
			const int32 Bone = Ref.FindBoneIndex(Name);
			return Bone == INDEX_NONE ? FVector::ZeroVector : Stands[Bone].GetLocation();
		};
		for (int32 Bone = 0; Bone < Ref.GetNum(); ++Bone)
		{
			const int32 Parent = Ref.GetParentIndex(Bone);
			Stands[Bone] = Parent == INDEX_NONE ? Ref.GetRefBonePose()[Bone] : Ref.GetRefBonePose()[Bone] * Stands[Parent];
			const FString Name = Ref.GetBoneName(Bone).ToString().ToLower();
			const int32 Right = Name.EndsWith(TEXT("_r")) ? 1 : 0;
			int32 Part = -1;
			if (Name.StartsWith(TEXT("upperarm")) || Name.StartsWith(TEXT("lowerarm")))
			{
				Part = Right;
			}
			else if (Name.StartsWith(TEXT("thigh")) || Name.StartsWith(TEXT("calf")))
			{
				Part = 2 + Right;
			}
			else if (Name.StartsWith(TEXT("spine")) || Name.StartsWith(TEXT("pelvis")) || Name.StartsWith(TEXT("clavicle")) || Name.StartsWith(TEXT("breast")) ||
				Name.StartsWith(TEXT("neck")) || Name.StartsWith(TEXT("belly")))
			{
				Part = 4;
			}
			Out.part[static_cast<size_t>(Bone)] = static_cast<int8_t>(Part);
		}
		if (Ref.FindBoneIndex(TEXT("pelvis")) != INDEX_NONE)
		{
			Out.hips = static_cast<float>(At(TEXT("pelvis")).Z * 0.01);
		}
		const TCHAR* const Ends[4][2] = {{TEXT("upperarm_l"), TEXT("hand_l")}, {TEXT("upperarm_r"), TEXT("hand_r")}, {TEXT("thigh_l"), TEXT("foot_l")}, {TEXT("thigh_r"), TEXT("foot_r")}};
		for (int32 Limb = 0; Limb < 4; ++Limb)
		{
			Out.limbs[Limb].from = ClothWornMetres(At(Ends[Limb][0]));
			Out.limbs[Limb].to = ClothWornMetres(At(Ends[Limb][1]));
		}
		return Out;
	}

	/** What hangs on the wearer (a rifle on the back, a holster, a pack) as bars, so that a cape lies over it. */
	void ClothWornGear(const ASimPawnActor& Wearer, std::vector<colony::cloth::Capsule>& Out)
	{
		TInlineComponentArray<UStaticMeshComponent*> Things(&Wearer);
		for (const UStaticMeshComponent* const Thing : Things)
		{
			const UStaticMesh* const Asset = Thing->IsVisible() && !Thing->bHiddenInGame ? Thing->GetStaticMesh() : nullptr;
			if (!Asset)
			{
				continue;
			}
			const FBox Box = Asset->GetBoundingBox();
			const FVector Size = Box.GetSize() * Thing->GetComponentScale().GetAbs();
			const int32 Long = Size.X >= Size.Y && Size.X >= Size.Z ? 0 : Size.Y >= Size.Z ? 1 : 2;
			if (Size[Long] < 8.0 || Size[Long] > 180.0)
			{
				continue;  // a buckle, or nothing that is worn
			}
			const double Across = 0.5 * FMath::Min(Size[(Long + 1) % 3], Size[(Long + 2) % 3]);
			FVector End = FVector::ZeroVector;
			End[Long] = 0.5 * Box.GetSize()[Long];
			const FTransform& Where = Thing->GetComponentTransform();
			// (A cape keeps its own room off all of these.)
			const float Round = FMath::Max(0.01f, static_cast<float>(Across * 0.01) - 0.03f);
			Out.push_back({ClothWornMetres(Where.TransformPosition(Box.GetCenter() - End)), ClothWornMetres(Where.TransformPosition(Box.GetCenter() + End)), Round, Round});
		}
	}
}

// ---- what stirs it ------------------------------------------------------------------------------------------------------

void UClothSubsystem::Knock(const FVector& At, const FVector& Velocity, float RadiusCm)
{
	if (bReady && Stir.blows.size() < 48)
	{
		Stir.blows.push_back({ClothWornMetres(At), ClothWornMetres(Velocity), RadiusCm * 0.01f});
	}
}

void UClothSubsystem::Shot(const FVector& From, const FVector& To, const FVector& Direction, float Damage)
{
	if (!bReady)
	{
		return;
	}
	const FVector Along = Direction.GetSafeNormal() * FMath::Clamp(350.0f + 12.0f * Damage, 350.0f, 900.0f);
	Knock(To, Along, 15.0f);
	// What hangs in its way and is simulated: a flag, a curtain.
	for (const colony::cloth::Live::Want& Want : Wants)
	{
		const FVector Top(Want.piece.origin.x * 100.0, Want.piece.origin.y * 100.0, Want.piece.origin.z * 100.0);
		const double High = Want.piece.height * Want.piece.scale * 100.0;
		const FVector Near = FMath::ClosestPointOnSegment(Top - FVector(0.0, 0.0, 0.5 * High), From, To);
		if (FVector::Dist(Near, Top - FVector(0.0, 0.0, 0.5 * High)) < 0.5 * FMath::Max(High, Want.piece.width * Want.piece.scale * 100.0))
		{
			Knock(Near, Along, 15.0f);
		}
	}
}

void UClothSubsystem::Blast(const FVector& At, float RadiusM)
{
	if (bReady && Blasts.size() < 12)
	{
		// (A little under where it goes off, so that it lifts what hangs.)
		colony::cloth::Gust Gust;
		Gust.at = ClothWornMetres(At - FVector(0.0, 0.0, 30.0));
		Gust.out = FMath::Clamp(ClothBlastAir * RadiusM, 12.0f, 45.0f);
		Gust.radius = 2.5f * RadiusM + 2.0f;
		Blasts.push_back(TPair<colony::cloth::Gust, float>(Gust, 0.0f));
	}
}

void UClothSubsystem::Passing(const FVector& Foot, const FVector& Velocity, float YawRadians, float HalfLength, float HalfWidth, float Height)
{
	if (!bReady || PassingBodies.size() >= 32)
	{
		return;
	}
	// Two lengths of rounded bar make its body; its wake is as wide again, and drags along what it passes.
	const FVector Ahead(FMath::Cos(YawRadians), FMath::Sin(YawRadians), 0.0);
	const FVector Middle = Foot + FVector(0.0, 0.0, 0.5 * Height);
	const float Round = 0.5f * FMath::Min(Height, 2.0f * HalfWidth);
	const FVector Side = FVector(-Ahead.Y, Ahead.X, 0.0) * FMath::Max(0.0f, HalfWidth - Round);
	const FVector Along = Ahead * FMath::Max(0.0f, HalfLength - Round);
	for (const double Way : {-1.0, 1.0})
	{
		PassingBodies.push_back({ClothWornMetres(Middle + Side * Way - Along), ClothWornMetres(Middle + Side * Way + Along), Round * 0.01f, Round * 0.01f});
	}
	if (Velocity.SizeSquared() > FMath::Square(150.0))
	{
		colony::cloth::Gust Wake;
		Wake.at = ClothWornMetres(Middle - Velocity.GetSafeNormal() * HalfLength);
		Wake.along = ClothWornMetres(Velocity * 0.6);
		Wake.radius = 0.01f * (HalfLength + HalfWidth) + 1.5f;
		PassingGusts.push_back(Wake);
	}
}

void UClothSubsystem::Stirred(float Seconds)
{
	// What was called for since the last step is this one's; the next gathers its own while this one runs.
	StirNow = std::move(Stir);
	Stir = {};
	for (TPair<colony::cloth::Gust, float>& One : Blasts)
	{
		// Out at once, then a weaker pull back in as the air returns.
		colony::cloth::Gust Now = One.Key;
		const float Gone = One.Value;
		Now.out *= Gone < 0.16f ? 1.0f : Gone < 0.34f ? FMath::Lerp(1.0f, -0.3f, (Gone - 0.16f) / 0.18f) : -0.3f * FMath::Max(0.0f, 1.0f - (Gone - 0.34f) / 0.56f);
		StirNow.gusts.push_back(Now);
		One.Value += Seconds;
	}
	std::erase_if(Blasts, [](const TPair<colony::cloth::Gust, float>& One) { return One.Value > ClothBlastSeconds; });
	StirNow.gusts.insert(StirNow.gusts.end(), PassingGusts.begin(), PassingGusts.end());
	for (const colony::cloth::Capsule& Body : PassingBodies)
	{
		Bodies.push_back(Body);
		BodyOf.push_back(MAX_uint32);
	}
	PassingGusts.clear();
	PassingBodies.clear();
}

const colony::cloth::Fabric* UClothSubsystem::GetFabricOf(int32 Tear) const
{
	const char* const Name = colony::cloth::fabricOfTear(Tear);
	return Name ? Rules.fabric(Name) : nullptr;
}

// ---- which garments -----------------------------------------------------------------------------------------------------

UClothSubsystem::FDressed* UClothSubsystem::DressedOf(const USkeletalMesh& Mesh, const ASimPawnActor& Wearer)
{
	const TArray<TPair<FName, float>> Shape = Wearer.GetShapeSliders();
	uint32 Key = 0;  // the same whatever order the sliders come in
	for (const TPair<FName, float>& Slider : Shape)
	{
		const int32 Step20 = FMath::RoundToInt32(Slider.Value * 20.0f);
		Key += Step20 == 0 ? 0 : HashCombineFast(GetTypeHash(Slider.Key), GetTypeHash(Step20));
	}
	const TPair<FObjectKey, uint32> At(FObjectKey(&Mesh), Key);
	const double Now = FPlatformTime::Seconds();
	if (const TUniquePtr<FDressed>* Known = Wardrobe.Find(At))
	{
		(*Known)->Used = Now;
		return Known->Get();
	}
	if (bDressedOne)
	{
		return nullptr;  // one a look, so that a crowd arriving never costs a hitch
	}
	bDressedOne = true;
	if (Wardrobe.Num() >= ClothWornKept)
	{
		for (auto It = Wardrobe.CreateIterator(); It; ++It)
		{
			const FDressed* const Old = It.Value().Get();
			const bool bWorn = Worn.ContainsByPredicate([Old](const TUniquePtr<FWorn>& One) { return One->Dressed == Old; });
			if (!bWorn && Now - Old->Used > 60.0)
			{
				It.RemoveCurrent();
			}
		}
	}
	FDressed& Made = *Wardrobe.Add(At, MakeUnique<FDressed>());
	Made.Used = Now;
	const FSkeletalMeshRenderData* const Data = Mesh.GetResourceForRendering();
	if (!Data || Data->LODRenderData.Num() == 0)
	{
		return &Made;
	}
	const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
	const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
	const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
	const uint32 Count = Positions.GetNumVertices();
	if (Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count)
	{
		return &Made;
	}
	std::vector<colony::cloth::WornPoint>& Points = Made.Points;
	Points.resize(Count);
	for (uint32 I = 0; I < Count; ++I)
	{
		Points[I].at = ClothWornMetres(FVector(Positions.VertexPosition(I)));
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
	for (colony::cloth::WornPoint& Point : Points)
	{
		const float All = Point.weights[0] + Point.weights[1] + Point.weights[2] + Point.weights[3];
		for (float& Weight : Point.weights)
		{
			Weight /= FMath::Max(All, 1.0f);
		}
	}
	Made.Body = ClothWornBody(Mesh.GetRefSkeleton());
	Made.Covers = colony::cloth::wornCovers(Points, Made.Body);
	return &Made;
}

void UClothSubsystem::GatherWorn(const FVector& Eye, float Metres, bool bFew)
{
	bDressedOne = false;
	for (const TUniquePtr<FWorn>& One : Worn)
	{
		One->bWanted = false;
	}
	for (TPair<TWeakObjectPtr<USkeletalMeshComponent>, FMarkRow>& Row : MarkRows)
	{
		Row.Value.bWanted = false;
	}
	// What it costs decides how many: a little fewer when it takes too long, back up when there is room.
	const float Allowed = FMath::Max(0.2f, GClothWornMs.GetValueOnGameThread());
	const float Took = static_cast<float>(StepSeconds * 1000.0);
	WornRoom = FMath::Clamp(WornRoom + (Took > Allowed ? -4.0f : Took < 0.6f * Allowed ? 1.0f : 0.0f), 4.0f, bFew ? ClothWornFew : static_cast<float>(colony::cloth::kWornSlots));
	const USimPawnSubsystem* const Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const USimSubsystem* const Sim = GetWorld()->GetSubsystem<USimSubsystem>();
	const float Marked = ClothMarkedNear;
	TArray<TPair<double, uint32>> Near;
	if (Pawns && Sim && !WornRules.empty())
	{
		for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Pair : Pawns->GetPawns())
		{
			const double Far = Pair.Value && !Pair.Value->IsHidden() ? FVector::Dist(Pair.Value->GetActorLocation(), Eye) * 0.01 : TNumericLimits<double>::Max();
			if (Far < Marked)
			{
				Near.Emplace(Far, Pair.Key);
			}
		}
	}
	Near.Sort([](const TPair<double, uint32>& A, const TPair<double, uint32>& B) { return A.Key < B.Key; });
	int32 Taken = 0;
	for (const TPair<double, uint32>& Person : Near)
	{
		const ASimPawnActor& Wearer = *Pawns->GetPawns()[Person.Value];
		struct FPiece
		{
			USkeletalMeshComponent* Mesh = nullptr;
			FDressed* Dressed = nullptr;
			uint32 Item = 0;
			float Puff = 0.0f;
			int32 Tear = 0;
		};
		TArray<FPiece, TInlineAllocator<8>> Pieces;
		const TArray<TObjectPtr<UMeshComponent>>& Meshes = Wearer.GetWornMeshes();
		for (int32 N = 0; N < Meshes.Num(); ++N)
		{
			USkeletalMeshComponent* const Mesh = Cast<USkeletalMeshComponent>(Meshes[N].Get());
			const USkeletalMesh* const Asset = Mesh && Mesh->IsVisible() ? Mesh->GetSkeletalMeshAsset() : nullptr;
			FDressed* const Dressed = Asset ? DressedOf(*Asset, Wearer) : nullptr;
			if (Dressed)
			{
				Pieces.Add({Mesh, Dressed, Wearer.GetWornMeshItems().IsValidIndex(N) ? Wearer.GetWornMeshItems()[N] : 0u, ClothWornNumber(*Mesh, MakeHumanGarmentPuffIndex),
					FMath::RoundToInt32(ClothWornNumber(*Mesh, MakeHumanGarmentTearIndex))});
			}
		}
		for (const FPiece& Piece : Pieces)
		{
			std::vector<colony::ClothMark> Marks;
			const colony::ThingView* const View = Sim->GetCurrentSnapshot().find(Wearer.GetThing());
			for (uint32 N = 0; View && N < View->apparelCount; ++N)
			{
				const colony::Snapshot& Snapshot = Sim->GetCurrentSnapshot();
				const size_t At = static_cast<size_t>(View->firstApparel) + N;
				if (At < Snapshot.apparel.size() && static_cast<uint32>(entt::to_integral(Snapshot.apparel[At].item)) == Piece.Item)
				{
					const size_t From = FMath::Min<size_t>(Snapshot.apparel[At].firstMark, Snapshot.clothMarks.size());
					const size_t Many = FMath::Min<size_t>(Snapshot.apparel[At].markCount, Snapshot.clothMarks.size() - From);
					Marks.assign(Snapshot.clothMarks.begin() + static_cast<std::ptrdiff_t>(From), Snapshot.clothMarks.begin() + static_cast<std::ptrdiff_t>(From + Many));
				}
			}
			MarkGarment(*Piece.Mesh, *Piece.Dressed, Piece.Item, ClothWornNumber(*Piece.Mesh, MakeHumanGarmentWearIndex), Marks, Wearer);
		}
		if (Person.Key >= Metres)
		{
			continue;
		}
		for (const FPiece& Piece : Pieces)
		{
			const std::string Name(TCHAR_TO_UTF8(*Piece.Mesh->GetSkeletalMeshAsset()->GetName()));
			const colony::cloth::WornRule* const Said = colony::cloth::wornRuleFor(WornRules, Name);
			colony::cloth::WornRule Rule = Said ? *Said : colony::cloth::WornRule{};
			if (Rule.fabric.empty())
			{
				const char* const By = colony::cloth::fabricOfTear(Piece.Tear);
				Rule.fabric = By ? By : "";
				Rule.fitted = true;
			}
			const colony::cloth::Fabric* const Fabric = Rule.still || Rule.fabric.empty() ? nullptr : Rules.fabric(Rule.fabric);
			if (!Fabric || Piece.Dressed->Points.empty())
			{
				continue;
			}
			FDressed& Dressed = *Piece.Dressed;
			if (!Dressed.bCut)
			{
				CutShells(Dressed, *Piece.Mesh->GetSkeletalMeshAsset(), Wearer, Rule);
			}
			const int32 Count = static_cast<int32>(Dressed.Shells.size());
			if (Count == 0 || Taken + Count > static_cast<int32>(WornRoom))
			{
				continue;
			}
			Taken += Count;
			int32 Under = 0;
			for (const FPiece& Over : Pieces)
			{
				Under |= Over.Mesh != Piece.Mesh && Over.Puff > Piece.Puff + 0.01f ? Over.Dressed->Covers : 0;
			}
			const TUniquePtr<FWorn>* const Has = Worn.FindByPredicate([&Piece](const TUniquePtr<FWorn>& One) { return One->Mesh == Piece.Mesh; });
			if (Has && (*Has)->Dressed == Piece.Dressed && (*Has)->Fabric == Fabric && (*Has)->Under == Under)
			{
				(*Has)->bWanted = true;
				(*Has)->bCoarse = bFew || Person.Key > ClothWornFine;
				continue;
			}
			const int32 Slot = Has ? INDEX_NONE : FreeSlots(Count);
			if (Slot == INDEX_NONE)
			{
				continue;  // the old one eases out first; next time
			}
			FWorn& Free = *Worn.Add_GetRef(MakeUnique<FWorn>());
			Free.Mesh = Piece.Mesh;
			Free.Wearer = Person.Value;
			Free.Dressed = Piece.Dressed;
			Free.Fabric = Fabric;
			Free.Under = Under;
			Free.Slot = Slot;
			Free.bWanted = true;
			Free.bCoarse = bFew || Person.Key > ClothWornFine;
			Free.Cloth.start(&Dressed.Shells, *Fabric, Under);
		}
	}
	for (auto It = MarkRows.CreateIterator(); It; ++It)
	{
		if (!It.Value().bWanted)
		{
			USkeletalMeshComponent* const Mesh = It.Key().Get();
			It.RemoveCurrent();
			if (Mesh)
			{
				TellMesh(*Mesh);
			}
		}
	}
}

void UClothSubsystem::CutShells(FDressed& Dressed, const USkeletalMesh& Mesh, const ASimPawnActor& Wearer, const colony::cloth::WornRule& Rule)
{
	Dressed.bCut = true;
	std::vector<colony::cloth::WornPoint> Shaped = Dressed.Points;
	for (const TPair<FName, float>& Slider : Wearer.GetShapeSliders())
	{
		const UMorphTarget* const Morph = Mesh.FindMorphTarget(Slider.Key);
		if (!Morph || Morph->GetMorphLODModels().Num() == 0)
		{
			continue;
		}
		for (const FMorphTargetDelta& Delta : Morph->GetMorphLODModels()[0].Vertices)
		{
			if (Delta.SourceIdx < Shaped.size())
			{
				Shaped[Delta.SourceIdx].at = Shaped[Delta.SourceIdx].at + ClothWornMetres(FVector(Delta.PositionDelta * Slider.Value));
			}
		}
	}
	Dressed.Shells = colony::cloth::WornShell::dress(Shaped, Rule, Dressed.Body, Film.shape.cols, Film.shape.rows);
	const int32 Bones = Mesh.GetRefSkeleton().GetNum();
	for (const colony::cloth::WornShell& Shell : Dressed.Shells)
	{
		for (const colony::cloth::WornPoint& Point : Shell.points)
		{
			for (int32 K = 0; K < 4; ++K)
			{
				if (Point.weights[K] > 0.0f && Point.bones[K] >= 0 && Point.bones[K] < Bones)
				{
					Dressed.Bones.AddUnique(Point.bones[K]);
				}
			}
		}
	}
	UE_LOG(LogClothWorn, Verbose, TEXT("%s: moves as %d shells of %s"), *Mesh.GetName(), static_cast<int32>(Dressed.Shells.size()), UTF8_TO_TCHAR(Rule.fabric.c_str()));
}

int32 UClothSubsystem::FreeSlots(int32 Count) const
{
	TStaticArray<bool, colony::cloth::kWornSlots> Used(InPlace, false);
	for (const TUniquePtr<FWorn>& One : Worn)
	{
		for (int32 K = 0; K < static_cast<int32>(One->Dressed->Shells.size()); ++K)
		{
			Used[One->Slot + K] = true;
		}
	}
	int32 Run = 0;
	for (int32 Slot = 0; Slot < colony::cloth::kWornSlots; ++Slot)
	{
		Run = Used[Slot] ? 0 : Run + 1;
		if (Run == Count)
		{
			return Slot + 1 - Count;
		}
	}
	return INDEX_NONE;
}

void UClothSubsystem::TellMesh(USkeletalMeshComponent& Mesh) const
{
	const TUniquePtr<FWorn>* const One = Worn.FindByPredicate([&Mesh](const TUniquePtr<FWorn>& Each) { return Each->Mesh == &Mesh; });
	const FMarkRow* const Row = MarkRows.Find(&Mesh);
	const int32 Said = (One && (*One)->bShown ? (*One)->Slot + 1 : 0) + (Row ? 64 * (Row->Row + 1) : 0);
	if (ClothWornNumber(Mesh, ClothShared::WornSlotDataIndex) != static_cast<float>(Said))
	{
		Mesh.SetCustomPrimitiveDataFloat(ClothShared::WornSlotDataIndex, static_cast<float>(Said));
	}
}

void UClothSubsystem::EndWorn(int32 Index)
{
	USkeletalMeshComponent* const Mesh = Worn[Index]->Mesh.Get();
	Worn.RemoveAt(Index);
	if (Mesh)
	{
		TellMesh(*Mesh);
	}
}

// ---- its damage ---------------------------------------------------------------------------------------------------------

void UClothSubsystem::MarkGarment(USkeletalMeshComponent& Mesh, const FDressed& Dressed, uint32 Item, float Wear, const std::vector<colony::ClothMark>& Marks, const ASimPawnActor& Wearer)
{
	if (!MarksPicture || Dressed.Points.empty() || (Marks.empty() && Wear < 0.03f))
	{
		return;
	}
	uint64 Key = 1469598103934665603ULL ^ Item;
	const auto Mix = [&Key](uint64 Value) { Key = (Key ^ Value) * 1099511628211ULL; };
	Mix(static_cast<uint64>(FMath::RoundToInt32(Wear * 16.0f)));
	for (const colony::ClothMark& Mark : Marks)
	{
		Mix(static_cast<uint64>(Mark.kind) | (static_cast<uint64>(Mark.place) << 8) | (static_cast<uint64>(Mark.size) << 16) | (static_cast<uint64>(Mark.seed) << 24));
	}
	FMarkRow* Mine = MarkRows.Find(&Mesh);
	if (Mine)
	{
		Mine->bWanted = true;
		if (Mine->Key == Key)
		{
			return;
		}
	}
	else
	{
		TStaticArray<bool, colony::cloth::kMarkRows> Used(InPlace, false);
		for (const TPair<TWeakObjectPtr<USkeletalMeshComponent>, FMarkRow>& Row : MarkRows)
		{
			Used[Row.Value.Row] = true;
		}
		int32 Free = 0;
		while (Free < colony::cloth::kMarkRows && Used[Free])
		{
			++Free;
		}
		if (Free == colony::cloth::kMarkRows)
		{
			return;  // the nearest have them all
		}
		Mine = &MarkRows.Add(&Mesh);
		Mine->Row = Free;
		Mine->bWanted = true;
	}
	Mine->Key = Key;
	colony::cloth::WornDamage Damage;
	Damage.marks = Marks;
	Damage.wear = Wear;
	Damage.seed = Item;
	// Where the blood is, there it was hit: the newest spots are the newest marks'.
	Damage.spots.assign(Marks.size(), {});
	const UBloodSubsystem* const Blood = GetWorld()->GetSubsystem<UBloodSubsystem>();
	const USkinBlood* const OnSkin = Blood ? Blood->GetSkinBlood() : nullptr;
	if (OnSkin && Wearer.GetMakeHumanMesh())
	{
		FLinearColor Spots[8];
		float Amounts[8] = {};
		float Wet = 0.0f;
		const int32 Many = OnSkin->GetClothSpots(Wearer.GetMakeHumanMesh(), Spots, Amounts, Wet);
		for (int32 N = 0; N < Many && N < static_cast<int32>(Marks.size()); ++N)
		{
			Damage.spots[Marks.size() - 1 - static_cast<size_t>(N)] = ClothWornMetres(FVector(Spots[N].R, Spots[N].G, Spots[N].B));
		}
	}
	const std::vector<float> Row = colony::cloth::damageTexels(Dressed.Points, Dressed.Body, Damage);
	const int32 Wide = colony::cloth::kDamageMarks * 2;
	for (int32 N = 0; N < Wide && static_cast<size_t>(N * 4 + 3) < Row.size(); ++N)
	{
		const float* const From = Row.data() + N * 4;
		MarkTexels[Mine->Row * Wide + N] = FVector4f(From[0], From[1], From[2], From[3]);
	}
	bMarksChanged = true;
	TellMesh(Mesh);
}

void UClothSubsystem::SendMarks()
{
	if (!bMarksChanged || !MarksPicture || !MarksPicture->GetResource())
	{
		return;
	}
	bMarksChanged = false;
	const int32 Wide = colony::cloth::kDamageMarks * 2;
	TArray<FVector4f>* const Copy = new TArray<FVector4f>(MarkTexels);
	const FUpdateTextureRegion2D* const Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Wide, colony::cloth::kMarkRows);
	MarksPicture->UpdateTextureRegions(0, 1, Region, Wide * sizeof(FVector4f), sizeof(FVector4f), reinterpret_cast<uint8*>(Copy->GetData()),
		[Copy](uint8*, const FUpdateTextureRegion2D* Regions)
		{
			delete Copy;
			delete Regions;
		});
}

// ---- moving it ----------------------------------------------------------------------------------------------------------

void UClothSubsystem::CarryWorn()
{
	const float Seconds = FMath::Clamp(GetWorld()->GetDeltaSeconds(), 0.0f, 0.1f);
	for (int32 Index = Worn.Num() - 1; Index >= 0; --Index)
	{
		FWorn& One = *Worn[Index];
		const USkeletalMeshComponent* const Mesh = One.Mesh.Get();
		const USkeletalMesh* const Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		One.Share = FMath::Clamp(One.Share + (One.bWanted ? Seconds : -Seconds) / ClothWornEase, 0.0f, 1.0f);
		if (!Asset || (!One.bWanted && One.Share <= 0.0f))
		{
			EndWorn(Index);
			continue;
		}
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		const TArray<FMatrix44f>& Unworn = Asset->GetRefBasesInvMatrix();
		One.Bones.resize(static_cast<size_t>(Ref.GetNum()));
		for (const int32 Bone : One.Dressed->Bones)
		{
			if (!Unworn.IsValidIndex(Bone) || !Ref.IsValidIndex(Bone))
			{
				continue;
			}
			const FMatrix Way = FMatrix(Unworn[Bone]) * Mesh->GetSocketTransform(Ref.GetBoneName(Bone), RTS_World).ToMatrixWithScale();
			const auto Axis = [&Way](const FVector& Of)
			{
				const FVector Goes = Way.TransformVector(Of);
				return colony::cloth::Vec{static_cast<float>(Goes.X), static_cast<float>(Goes.Y), static_cast<float>(Goes.Z)};
			};
			One.Bones[static_cast<size_t>(Bone)] = {Axis(FVector::XAxisVector), Axis(FVector::YAxisVector), Axis(FVector::ZAxisVector), ClothWornMetres(Way.GetOrigin())};
		}
		One.Middle = Mesh->Bounds.Origin;
		const colony::cloth::Vec Middle = ClothWornMetres(One.Middle);
		const float Open = OpenAt(One.Middle, 0.0f);
		const float Speed = Weather.strength * Open * (1.0f + Weather.gustShare * colony::cloth::gustAt(Weather, Middle.x, Middle.y)) * colony::cloth::kWindMetres;
		One.Air.velocity = {Speed * Weather.dirX, Speed * Weather.dirY, 0.0f};
		One.Air.gusts.clear();
		for (const colony::cloth::Gust& Gust : StirNow.gusts)
		{
			if (colony::cloth::distance(Gust.at, Middle) < Gust.radius + 1.2f)
			{
				One.Air.gusts.push_back(Gust);
			}
		}
		for (const colony::cloth::Blow& Blow : StirNow.blows)
		{
			if (colony::cloth::distance(Blow.at, Middle) < Blow.radius + 1.6f)
			{
				One.Cloth.knock(Blow.at, Blow.speed, Blow.radius);
			}
		}
		// The wearer's own body a little in, for the garment is cut close to it (all of it and always in the same order, for a cape is
		// swept along by it); everyone else's as it is.
		One.Own.clear();
		One.Others.clear();
		float Lowest = TNumericLimits<float>::Max();
		for (size_t N = 0; N < Bodies.size(); ++N)
		{
			colony::cloth::Capsule Body = Bodies[N];
			const bool bMine = BodyOf[N] == One.Wearer;
			const FVector A(Body.a.x, Body.a.y, Body.a.z);
			const FVector B(Body.b.x, Body.b.y, Body.b.z);
			if (!bMine && FMath::PointDistToSegment(One.Middle * 0.01, A, B) > 1.6 + FMath::Max(Body.ra, Body.rb))
			{
				continue;
			}
			if (bMine)
			{
				Lowest = FMath::Min(Lowest, FMath::Min(Body.a.z - Body.ra, Body.b.z - Body.rb));
				Body.ra = 0.92f * (Body.ra - 0.015f);
				Body.rb = 0.92f * (Body.rb - 0.015f);
				One.Own.push_back(Body);
			}
			else
			{
				One.Others.push_back(Body);
			}
		}
		const bool bCape = std::any_of(One.Dressed->Shells.begin(), One.Dressed->Shells.end(), [](const colony::cloth::WornShell& Shell) { return Shell.cape; });
		const USimPawnSubsystem* const Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const TObjectPtr<ASimPawnActor>* const Wearer = Pawns && bCape ? Pawns->GetPawns().Find(One.Wearer) : nullptr;
		One.bGround = Wearer && *Wearer;
		if (One.bGround)
		{
			// What it stands or lies on. In a bed or on a table that is under its lowest part, not the floor beside it.
			const float Foot = static_cast<float>((*Wearer)->GetActorLocation().Z * 0.01);
			One.Ground = {{0.0f, 0.0f, 1.0f}, Lowest > Foot && Lowest < Foot + 1.2f ? Lowest : Foot};
			ClothWornGear(**Wearer, One.Own);
		}
	}
}

void UClothSubsystem::ShowWorn(FWorn& One)
{
	const int32 Cols = Film.shape.cols;
	const int32 Wide = Cols * colony::cloth::kLiveSides;
	const std::vector<colony::cloth::WornShell>& Parts = One.Dressed->Shells;
	const int32 Folds = FMath::RoundToInt32(One.Cloth.wave() * 1000.0f);
	for (int32 K = 0; K < static_cast<int32>(Parts.size()); ++K)
	{
		const colony::cloth::WornShell& Shell = Parts[static_cast<size_t>(K)];
		const int32 Slot = One.Slot + K;
		Texels[Slot] = FVector4f(Shell.widest, static_cast<float>(static_cast<int32>(Parts.size()) + 8 * Folds), static_cast<float>(Shell.cols + 64 * Shell.rows), One.Share);
		Texels[Wide + Slot] = FVector4f(Shell.origin.x, Shell.origin.y, Shell.origin.z, Shell.top);
		Texels[2 * Wide + Slot] = FVector4f(Shell.z.x, Shell.z.y, Shell.z.z, Shell.bottom);
		Texels[3 * Wide + Slot] = FVector4f(Shell.x.x, Shell.x.y, Shell.x.z, Shell.gap > 0.0f ? 4.0f + Shell.gap : static_cast<float>(Shell.side));
		const std::vector<colony::cloth::Vec>& Off = One.Cloth.off(K);
		const std::vector<colony::cloth::Vec>& Turns = One.Cloth.turns(K);
		const std::vector<colony::cloth::Vec>& Pushed = One.Cloth.pushed(K);
		for (int32 Row = 0; Row < Shell.rows; ++Row)
		{
			FVector4f* const Line = &Texels[(colony::cloth::kLiveTop + Slot * Film.shape.rows + Row) * Wide];
			for (int32 Col = 0; Col < Shell.cols; ++Col)
			{
				const size_t N = static_cast<size_t>(Row * Shell.cols + Col);
				const FVector4f Here(Off[N].x, Off[N].y, Off[N].z, colony::cloth::wornPack(Turns[N]));
				Line[Cols + Col] = One.bShown ? Line[Col] : Here;
				Line[Col] = Here;
				Line[2 * Cols + Col] = FVector4f(Pushed[N].x, Pushed[N].y, Pushed[N].z, 0.0f);
				if (One.bShown && !One.Cloth.asleep())
				{
					MostMoved = FMath::Max(MostMoved, FVector3f::Dist(FVector3f(Here), FVector3f(Line[Cols + Col])));
				}
			}
		}
	}
	if (!One.bShown)
	{
		One.bShown = true;
		if (USkeletalMeshComponent* const Mesh = One.Mesh.Get())
		{
			TellMesh(*Mesh);
		}
	}
}
