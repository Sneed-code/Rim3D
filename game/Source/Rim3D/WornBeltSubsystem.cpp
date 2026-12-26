#include "WornBeltSubsystem.h"

#include "Animation/MorphTarget.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "ReferenceSkeleton.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"

#include "BlastFxSubsystem.h"
#include "FieldBubbleShared.h"
#include "FieldBubbleSubsystem.h"
#include "HoldDraw.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "WornBeltShared.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/ShieldBelt.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogWornBelt, Log, All);

namespace fit = colony::beltfit;

static TAutoConsoleVariable<float> GWornBeltNear(TEXT("Belts.Near"), 14.0f,
	TEXT("Metres: a shield belt this near follows the bending body every frame and gives way to it; farther off it rides on the spine."));
static TAutoConsoleVariable<float> GWornBeltFar(TEXT("Belts.Far"), 70.0f, TEXT("Metres: shield belts farther off than this aren't drawn."));

namespace
{
	constexpr double WornBeltHumCm = 1200.0;

	/** The wearer at rest, in Lead's reference pose: x forward, y left, z up from the belt's middle, metres. */
	struct FWornBeltFrame
	{
		FVector At = FVector::ZeroVector;
		FVector Ahead = FVector::RightVector;
		FVector Left = FVector::ForwardVector;
		FVector Up = FVector::UpVector;
		/** World metres of one unit of the mesh. */
		double Metres = 0.01;

		fit::P3 In(const FVector& P) const
		{
			const FVector D = (P - At) * Metres;
			return fit::P3{D | Ahead, D | Left, D | Up};
		}
		FMatrix Out() const
		{
			const double S = 1.0 / Metres;
			return FMatrix(FPlane(Ahead * S, 0.0), FPlane(Left * S, 0.0), FPlane(Up * S, 0.0), FPlane(At, 1.0));
		}
	};

	/** Between the drawn side's left-handed frame and the rule's right-handed one: y the other way, cm to metres. */
	const FMatrix WornBeltFlip(FPlane(0.01, 0.0, 0.0, 0.0), FPlane(0.0, -0.01, 0.0, 0.0), FPlane(0.0, 0.0, 0.01, 0.0), FPlane(0.0, 0.0, 0.0, 1.0));
	FVector WornBeltCm(const fit::P3& P) { return FVector(P.x * 100.0, -P.y * 100.0, P.z * 100.0); }
	FVector WornBeltWay(const fit::P3& P) { return FVector(P.x, -P.y, P.z); }

	enum class EWornBeltPart : uint8
	{
		Other,
		Trunk,
		Thigh,
		Tail,
	};

	/** What a bone belongs to: the first of its line that says so (correctives, flesh and cloth bones go by their parents). */
	EWornBeltPart WornBeltPart(const FReferenceSkeleton& Ref, int32 Bone)
	{
		for (int32 B = Bone; B != INDEX_NONE; B = Ref.GetParentIndex(B))
		{
			const FString Name = Ref.GetBoneName(B).ToString().ToLower();
			if (Name.StartsWith(TEXT("tail")))
			{
				return EWornBeltPart::Tail;
			}
			if (Name.StartsWith(TEXT("thigh")))
			{
				return EWornBeltPart::Thigh;
			}
			if (Name.StartsWith(TEXT("spine")) || Name.StartsWith(TEXT("pelvis")))
			{
				return EWornBeltPart::Trunk;
			}
			for (const TCHAR* const Off : {TEXT("clavicle"), TEXT("neck"), TEXT("calf"), TEXT("wing"), TEXT("upperarm"), TEXT("head")})
			{
				if (Name.StartsWith(Off))
				{
					return EWornBeltPart::Other;
				}
			}
		}
		return EWornBeltPart::Other;
	}

	/** Every bone's place in the reference pose, in the mesh's own space. */
	TArray<FTransform> WornBeltRest(const FReferenceSkeleton& Ref)
	{
		TArray<FTransform> Out;
		const TArray<FTransform>& Local = Ref.GetRefBonePose();
		Out.SetNum(Ref.GetNum());
		for (int32 B = 0; B < Ref.GetNum(); ++B)
		{
			const int32 Parent = Ref.GetParentIndex(B);
			Out[B] = Parent == INDEX_NONE ? Local[B] : Local[B] * Out[Parent];
		}
		return Out;
	}

	bool WornBeltShown(const USkeletalMeshComponent& Mesh)
	{
		return Mesh.IsRegistered() && Mesh.IsVisible() && !Mesh.bHiddenInGame && Mesh.GetSkeletalMeshAsset();
	}

	/** Everything skinned a pawn is drawn with: its own and its MetaHuman's. */
	void WornBeltMeshes(const ASimPawnActor& Actor, TArray<USkeletalMeshComponent*>& Out)
	{
		TInlineComponentArray<USkeletalMeshComponent*> Own(&Actor);
		Out.Append(Own);
		if (const AActor* const Person = Actor.GetMetaHuman(); Person && Person != &Actor)
		{
			TInlineComponentArray<USkeletalMeshComponent*> Theirs(Person);
			Out.Append(Theirs);
		}
		Out.RemoveAll([](const USkeletalMeshComponent* Mesh) { return !Mesh || !WornBeltShown(*Mesh); });
	}

	/** The skeleton the belt rides on: the drawn body's. */
	USkeletalMeshComponent* WornBeltLead(const ASimPawnActor& Actor)
	{
		for (USkeletalMeshComponent* const Mesh : {Actor.GetMakeHumanMesh(), Actor.GetSkinBody(), Actor.GetBody()})
		{
			if (Mesh && Mesh->GetSkeletalMeshAsset() && Mesh->GetBoneIndex(TEXT("spine_02")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("thigh_l")) != INDEX_NONE)
			{
				return Mesh;
			}
		}
		return nullptr;
	}

	/** Adds one mesh's drawn points near the waist, at rest in Lead's frame, sliders included. Tails apart. False if the mesh
	 *  keeps no copy to read (a cooked build). */
	bool WornBeltRead(const USkeletalMeshComponent& Mesh, const FReferenceSkeleton& LeadRef, const TArray<FTransform>& LeadRest, const FWornBeltFrame& Frame,
		std::vector<fit::BodyPoint>& Out, std::vector<fit::P3>& OutTail)
	{
		const USkeletalMesh* const Asset = Mesh.GetSkeletalMeshAsset();
		FSkeletalMeshRenderData* const Data = Asset ? Asset->GetResourceForRendering() : nullptr;
		if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return false;
		}
		const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		const uint32 Count = Positions.GetNumVertices();
		const TArray<FMatrix44f>& InvRef = Asset->GetRefBasesInvMatrix();
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		if (Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count || InvRef.Num() != Ref.GetNum())
		{
			return false;
		}
		// Each of its bones in Lead: the one of that name, else the nearest of its parents that Lead has.
		TArray<int32> InLead;
		TArray<EWornBeltPart> Parts;
		TArray<FMatrix44f> ToRest;
		for (int32 B = 0; B < Ref.GetNum(); ++B)
		{
			int32 Found = LeadRef.FindBoneIndex(Ref.GetBoneName(B));
			int32 From = B;
			while (Found == INDEX_NONE && Ref.GetParentIndex(From) != INDEX_NONE)
			{
				From = Ref.GetParentIndex(From);
				Found = LeadRef.FindBoneIndex(Ref.GetBoneName(From));
			}
			InLead.Add(Found);
			Parts.Add(WornBeltPart(Ref, B));
			ToRest.Add(Found == INDEX_NONE ? FMatrix44f::Identity : InvRef[From] * FMatrix44f(LeadRest[Found].ToMatrixWithScale()));
		}
		// What lies near the waist, before anything is worked out for it.
		TArray<int32> Kept;
		Kept.Init(INDEX_NONE, Count);
		TArray<FVector3f> Shaped;
		TArray<uint32> Which;
		for (uint32 V = 0; V < Count; ++V)
		{
			const FVector3f P = Positions.VertexPosition(V);
			if (FMath::Abs(((FVector(P) - Frame.At) | Frame.Up) * Frame.Metres) < 0.46)
			{
				Kept[V] = Shaped.Add(P);
				Which.Add(V);
			}
		}
		for (const TObjectPtr<UMorphTarget>& Morph : Asset->GetMorphTargets())
		{
			const float W = Morph ? Mesh.GetMorphTarget(Morph->GetFName()) : 0.0f;
			if (FMath::Abs(W) < 0.01f || Morph->GetMorphLODModels().Num() == 0)
			{
				continue;
			}
			for (const FMorphTargetDelta& Delta : Morph->GetMorphLODModels()[0].Vertices)
			{
				if (Delta.SourceIdx < Count && Kept[Delta.SourceIdx] != INDEX_NONE)
				{
					Shaped[Kept[Delta.SourceIdx]] += Delta.PositionDelta * W;
				}
			}
		}
		const uint32 Influences = Weights.GetMaxBoneInfluences();
		for (int32 S = 0; S < Lod.RenderSections.Num(); ++S)
		{
			const FSkelMeshRenderSection& Section = Lod.RenderSections[S];
			if (!Mesh.IsMaterialSectionShown(Section.MaterialIndex, 0))
			{
				continue;
			}
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Count; ++V)
			{
				if (Kept[V] == INDEX_NONE)
				{
					continue;
				}
				FVector3f P = FVector3f::ZeroVector;
				float Total = 0.0f;
				float Share[4] = {};  // by part
				fit::BodyPoint Point;
				for (uint32 K = 0; K < Influences; ++K)
				{
					const float W = static_cast<float>(Weights.GetBoneWeight(V, K));
					const int32 Local = static_cast<int32>(Weights.GetBoneIndex(V, K));
					if (W <= 0.0f || !Section.BoneMap.IsValidIndex(Local))
					{
						continue;
					}
					const int32 Bone = Section.BoneMap[Local];
					if (!InLead.IsValidIndex(Bone) || InLead[Bone] == INDEX_NONE)
					{
						continue;
					}
					P += FVector3f(ToRest[Bone].TransformPosition(Shaped[Kept[V]])) * W;
					Total += W;
					Share[static_cast<int32>(Parts[Bone])] += W;
					// The four that carry it most, one entry a bone.
					size_t Slot = 0;
					for (size_t J = 0; J < 4; ++J)
					{
						if (Point.bone[J] == InLead[Bone])
						{
							Slot = J;
							break;
						}
						Slot = Point.share[J] < Point.share[Slot] ? J : Slot;
					}
					if (Point.bone[Slot] == InLead[Bone])
					{
						Point.share[Slot] += W;
					}
					else if (W > Point.share[Slot])
					{
						Point.bone[Slot] = InLead[Bone];
						Point.share[Slot] = W;
					}
				}
				if (Total <= 0.0f)
				{
					continue;
				}
				Point.at = Frame.In(FVector(P / Total));
				if (Share[static_cast<int32>(EWornBeltPart::Tail)] > 0.5f * Total)
				{
					OutTail.push_back(Point.at);
					continue;
				}
				const float Thigh = Share[static_cast<int32>(EWornBeltPart::Thigh)];
				if (Share[static_cast<int32>(EWornBeltPart::Trunk)] + Thigh < 0.6f * Total)
				{
					continue;
				}
				Point.thigh = Thigh / Total;
				const float Four = Point.share[0] + Point.share[1] + Point.share[2] + Point.share[3];
				for (float& One : Point.share)
				{
					One /= Four;
				}
				Out.push_back(Point);
			}
		}
		return true;
	}

	/** Puts a rule's triangles into a section, made the first time and only moved after. */
	void WornBeltSection(UProceduralMeshComponent& Skin, int32 Section, const fit::Skin3& From, UMaterialInterface* Material)
	{
		const int32 Num = static_cast<int32>(From.corners.size());
		TArray<FVector> At;
		TArray<FVector> Normals;
		TArray<FProcMeshTangent> Tangents;
		TArray<FVector2D> Uv;
		At.Reserve(Num);
		Normals.Reserve(Num);
		Tangents.Reserve(Num);
		Uv.Reserve(Num);
		for (const fit::Skin3::Corner& C : From.corners)
		{
			At.Add(WornBeltCm(C.at));
			Normals.Add(WornBeltWay(C.normal));
			Tangents.Add(FProcMeshTangent(WornBeltWay(C.along), true));
			Uv.Add(FVector2D(C.u, 1.0 - C.v));
		}
		const FProcMeshSection* const Have = Skin.GetProcMeshSection(Section);
		if (Have && Have->ProcVertexBuffer.Num() == Num)
		{
			Skin.UpdateMeshSection(Section, At, Normals, Uv, TArray<FColor>(), Tangents);
			return;
		}
		// Seen in a mirror (y the other way) their order is already Unreal's.
		TArray<int32> Triangles;
		Triangles.Append(From.triangles.data(), static_cast<int32>(From.triangles.size()));
		Skin.CreateMeshSection(Section, At, Triangles, Normals, Uv, TArray<FColor>(), Tangents, false);
		Skin.SetMaterial(Section, Material);
	}

	/** Where a unit's model stands: its back's middle at its origin, its front to +Y, the wearer's left +X. */
	FTransform WornBeltUnit(const fit::Seat& Seat, double Scale)
	{
		const FMatrix Turn = FRotationMatrix::MakeFromZY(WornBeltWay(Seat.up), WornBeltWay(Seat.out));
		return FTransform(Turn.ToQuat(), WornBeltCm(Seat.at), FVector(Scale));
	}
}

// ---- the subsystem ----

TStatId UWornBeltSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWornBeltSubsystem, STATGROUP_Tickables);
}

void UWornBeltSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* const Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Bridge;
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UWornBeltSubsystem::OnSimEvent);
	}
	Collection.InitializeDependency<USimPawnSubsystem>();
	Collection.InitializeDependency<UFieldBubbleSubsystem>();
}

void UWornBeltSubsystem::Deinitialize()
{
	if (USimSubsystem* const Bridge = BridgeSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	Belts.Reset();
	Super::Deinitialize();
}

bool UWornBeltSubsystem::LoadArt()
{
	if (!bArtTried)
	{
		bArtTried = true;
		StrapMaterial = LoadObject<UMaterialInterface>(nullptr, WornBeltShared::StrapPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!StrapMaterial)
		{
			UE_LOG(LogWornBelt, Warning, TEXT("Worn shield belts are not drawn: run the art step belt-art"));
		}
	}
	return StrapMaterial != nullptr;
}

UStaticMesh* UWornBeltSubsystem::UnitMesh(const char* Model)
{
	const FName Name(ANSI_TO_TCHAR(Model));
	if (const TObjectPtr<UStaticMesh>* const Known = UnitMeshes.Find(Name))
	{
		return *Known;
	}
	const FString Path = FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Name.ToString(), *Name.ToString(), *Name.ToString());
	UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh)
	{
		UE_LOG(LogWornBelt, Warning, TEXT("No model %s"), *Path);
	}
	UnitMeshes.Add(Name, Mesh);
	return Mesh;
}

UWornBeltSubsystem::FBelt& UWornBeltSubsystem::BeltOf(ASimPawnActor& Actor, colony::DefId Def)
{
	FBelt& Belt = Belts.FindOrAdd(TObjectKey<ASimPawnActor>(&Actor));
	Belt.Actor = &Actor;
	if (Belt.Def != Def)
	{
		Remove(Belt);
		Belt.Def = Def;
		Belt.Key = 0;
		Belt.NextCheck = 0.0;
	}
	Belt.SeenFrame = Frame;
	return Belt;
}

void UWornBeltSubsystem::ShowOn(ASimPawnActor& Actor, colony::DefId Def)
{
	if (!Def.valid())
	{
		if (FBelt* const Known = Belts.Find(TObjectKey<ASimPawnActor>(&Actor)))
		{
			Remove(*Known);
			Belts.Remove(TObjectKey<ASimPawnActor>(&Actor));
		}
		return;
	}
	FBelt& Belt = BeltOf(Actor, Def);
	Belt.bOfSim = false;
	Belt.Lamp = Belt.Lamp < 0.0f ? -1.0f : Belt.Lamp;
}

colony::DefId UWornBeltSubsystem::DrawnOn(const ASimPawnActor& Actor) const
{
	const FBelt* const Belt = Belts.Find(TObjectKey<ASimPawnActor>(&Actor));
	return Belt ? Belt->Def : colony::DefId{};
}

void UWornBeltSubsystem::Hide(FBelt& Belt)
{
	if (UProceduralMeshComponent* const Skin = Belt.Skin.Get(); Skin && Skin->IsVisible())
	{
		Skin->SetVisibility(false, true);
	}
}

void UWornBeltSubsystem::Remove(FBelt& Belt)
{
	for (const TWeakObjectPtr<UStaticMeshComponent>& Unit : Belt.Units)
	{
		if (Unit.IsValid())
		{
			Unit->DestroyComponent();
		}
	}
	Belt.Units.Reset();
	if (Belt.Skin.IsValid())
	{
		Belt.Skin->DestroyComponent();
	}
	Belt.Skin.Reset();
	Belt.Worn = colony::beltfit::Worn();
	Belt.Lamp = -1.0f;
}

void UWornBeltSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	++Frame;
	bMeasured = false;
	USimSubsystem* const Bridge = BridgeSource.Get();
	const USimPawnSubsystem* const Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (Bridge && Bridge->GetSim() && Pawns)
	{
		DrawShown(*Bridge, *Pawns, DeltaTime);
		for (const int32 Tile : Bridge->GetBeyondTiles())
		{
			const FSimBeyondLook Look(*Bridge, Tile);
			if (Look.IsOpen())
			{
				DrawShown(*Bridge, *Pawns, DeltaTime);
			}
		}
	}
	for (auto It = Belts.CreateIterator(); It; ++It)
	{
		FBelt& Belt = It.Value();
		ASimPawnActor* const Actor = Belt.Actor.Get();
		// The character screen's own body is told each frame, before or after this one.
		if (!Actor || Belt.SeenFrame + (Belt.bOfSim ? 0 : 2) < Frame)
		{
			Remove(Belt);
			It.RemoveCurrent();
		}
		else if (!Belt.bOfSim)
		{
			Update(*Actor, Belt, DeltaTime);
		}
	}
}

void UWornBeltSubsystem::DrawShown(USimSubsystem& Source, const USimPawnSubsystem& Pawns, float DeltaTime)
{
	const colony::Sim* const Sim = Source.GetSim();
	const colony::Snapshot& Snapshot = Source.GetCurrentSnapshot();
	UFieldBubbleSubsystem* const Bubbles = GetWorld()->GetSubsystem<UFieldBubbleSubsystem>();
	if (!Sim)
	{
		return;
	}
	const APlayerCameraManager* const Listener = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	USoundSubsystem* const Sounds = Listener && Source.GetSpeed() != 0 ? GetWorld()->GetSubsystem<USoundSubsystem>() : nullptr;
	const FVector Ear = Listener ? Listener->GetCameraLocation() : FVector::ZeroVector;
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.apparelCount == 0 || (View.category != colony::ThingCategory::Pawn && View.category != colony::ThingCategory::Corpse) || View.hideGear || View.swimwear)
		{
			continue;
		}
		colony::DefId Def;
		for (uint32 I = 0; I < View.apparelCount && View.firstApparel + I < Snapshot.apparel.size(); ++I)
		{
			const colony::DefId Worn = Snapshot.apparel[View.firstApparel + I].def;
			Def = Sim->belts().isBelt(Worn) ? Worn : Def;
		}
		ASimPawnActor* const Actor = Def.valid() ? Pawns.FindPawn(View.id) : nullptr;
		if (!Actor)
		{
			continue;
		}
		FBelt& Belt = BeltOf(*Actor, Def);
		Belt.bOfSim = true;
		Belt.bUp = View.beltUp;
		Belt.bBroken = View.beltBroken;
		Belt.Fill = View.beltFill;
		if (FVector Feet; Bubbles && View.beltRadius > 0.0f && !Actor->IsHidden() && Source.GetBlendedLocation(View.id, Feet))
		{
			Bubbles->Hold(View.id, Feet + FVector(0.0, 0.0, View.beltMiddle * 100.0), View.beltRadius, View.beltUp, View.beltFill, FieldBubbleShared::Blue);
			// Its hum, heard only close by.
			if (Sounds && View.beltUp && FVector::DistSquared(Ear, Feet) < FMath::Square(WornBeltHumCm))
			{
				const std::string Hum = Sim->defs().get(Def).text("visual.sound.fieldHum");
				if (!Hum.empty())
				{
					Sounds->HoldLoop(UTF8_TO_TCHAR(Hum.c_str()), (0x5Bull << 48) | static_cast<uint64>(entt::to_integral(View.id)),
						Feet + FVector(0.0, 0.0, View.beltMiddle * 100.0));
				}
			}
		}
		Update(*Actor, Belt, DeltaTime);
	}
}

void UWornBeltSubsystem::Update(ASimPawnActor& Actor, FBelt& Belt, float DeltaTime)
{
	// A frozen frame must not swallow a flash.
	const float Step = FMath::Min(DeltaTime, 0.05f);
	Belt.BrokeAge = FMath::Min(Belt.BrokeAge + Step, 9.0f);
	double Far = 0.0;
	if (Belt.bOfSim)
	{
		const APlayerCameraManager* const Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
		Far = Camera ? FVector::Dist(Camera->GetCameraLocation(), Actor.GetActorLocation()) * 0.01 : 0.0;
	}
	if (Actor.IsHidden() || Actor.IsGibbed() || Far > GWornBeltFar.GetValueOnGameThread() || !LoadArt())
	{
		Hide(Belt);
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= Belt.NextCheck && !bMeasured)
	{
		Belt.NextCheck = Now + 0.5 + 0.3 * FMath::Frac(0.618 * Actor.GetUniqueID());
		if (!Measure(Actor, Belt))
		{
			Belt.Worn = colony::beltfit::Worn();
		}
	}
	if (!Belt.Worn.valid() || !Belt.Lead.IsValid() || !Belt.Skin.IsValid())
	{
		Hide(Belt);
		return;
	}
	const bool bNew = !Belt.Skin->IsVisible();
	if (Far < GWornBeltNear.GetValueOnGameThread())
	{
		Place(Actor, Belt, true);
	}
	else if (bNew || Now >= Belt.NextRigid)
	{
		Belt.NextRigid = Now + 0.25;
		Place(Actor, Belt, false);
	}
	if (bNew)
	{
		Belt.Skin->SetVisibility(true, true);
	}
	// The lamps: steady while the field is up, dim while the hands keep it down, dark once it has broken, with a slow pulse
	// that quickens as it fills.
	float Lamp = Belt.bUp || !Belt.bOfSim ? 1.0f : 0.25f;
	if (Belt.bBroken)
	{
		const double Beat = FMath::Lerp(0.35, 1.1, static_cast<double>(Belt.Fill));
		Lamp = Belt.BrokeAge < 1.4f ? 0.0f : 0.35f * FMath::Max(0.0f, static_cast<float>(FMath::Sin(Now * UE_DOUBLE_TWO_PI * Beat)));
	}
	SetLamps(Belt, Lamp);
	Sputter(Belt, Step);
}

void UWornBeltSubsystem::SetLamps(FBelt& Belt, float Lamp)
{
	if (FMath::Abs(Lamp - Belt.Lamp) < 0.03f && (Lamp > 0.0f) == (Belt.Lamp > 0.0f))
	{
		return;
	}
	Belt.Lamp = Lamp;
	for (const TWeakObjectPtr<UStaticMeshComponent>& Unit : Belt.Units)
	{
		if (!Unit.IsValid())
		{
			continue;
		}
		for (int32 Slot = 0; Slot < Unit->GetNumMaterials(); ++Slot)
		{
			UMaterialInstanceDynamic* const Made = Unit->CreateDynamicMaterialInstance(Slot);
			float Full = 1.0f;
			const FMaterialParameterInfo Strength(TEXT("EmissiveStrength"));
			if (Made && Made->Parent && Made->Parent->GetScalarParameterValue(Strength, Full))
			{
				Made->SetScalarParameterValue(Strength.Name, Full * Lamp);
			}
		}
	}
}

bool UWornBeltSubsystem::Measure(ASimPawnActor& Actor, FBelt& Belt)
{
	USkeletalMeshComponent* const Lead = WornBeltLead(Actor);
	if (!Lead)
	{
		return false;
	}
	TArray<USkeletalMeshComponent*> Meshes;
	WornBeltMeshes(Actor, Meshes);
	uint64 Key = Belt.Def.value + 1;
	const auto Mix = [&Key](uint64 More) { Key = (Key ^ More) * 1099511628211ull; };
	Mix(GetTypeHash(Lead->GetSkeletalMeshAsset()));
	const double Size = Lead->GetComponentTransform().GetScale3D().Z;
	Mix(static_cast<uint64>(FMath::RoundToInt(Size * 200.0)));
	for (const USkeletalMeshComponent* const Mesh : Meshes)
	{
		Mix(GetTypeHash(Mesh->GetSkeletalMeshAsset()));
		if (Mesh == Lead)
		{
			for (const TPair<FName, float>& One : Actor.GetShapeSliders())
			{
				Mix(GetTypeHash(One.Key) + static_cast<uint64>(FMath::RoundToInt(One.Value * 20.0f) + 4096));
			}
		}
	}
	if (Key == Belt.Key && Belt.Lead == Lead)
	{
		return Belt.Worn.valid();
	}
	bMeasured = true;
	Belt.Key = Key;
	Belt.Lead = Lead;

	const FReferenceSkeleton& Ref = Lead->GetSkeletalMeshAsset()->GetRefSkeleton();
	const TArray<FTransform> Rest = WornBeltRest(Ref);
	const auto Joint = [&Ref, &Rest](const TCHAR* Name, FVector& OutAt)
	{
		const int32 Bone = Ref.FindBoneIndex(Name);
		if (Bone != INDEX_NONE)
		{
			OutAt = Rest[Bone].GetLocation();
		}
		return Bone != INDEX_NONE;
	};
	FVector Pelvis, Spine, Neck, Head, LegL, LegR;
	if (!Joint(TEXT("pelvis"), Pelvis) || !Joint(TEXT("spine_02"), Spine) || !Joint(TEXT("neck_01"), Neck) || !Joint(TEXT("head"), Head) || !Joint(TEXT("thigh_l"), LegL) ||
		!Joint(TEXT("thigh_r"), LegR))
	{
		return false;
	}
	FWornBeltFrame Frame3;
	Frame3.Metres = 0.01 * Size;
	Frame3.Up = FVector::UpVector;  // every body stands upright in its reference pose
	Frame3.Left = FVector::VectorPlaneProject(LegL - LegR, Frame3.Up).GetSafeNormal();
	Frame3.Ahead = FVector::CrossProduct(Frame3.Up, Frame3.Left) * -1.0;  // left-handed: up x left is behind
	// The waist: spine_02 of three; a spine of five has its joints elsewhere, the same height lies 0.275 up from hips to neck.
	const bool bFive = Ref.FindBoneIndex(TEXT("spine_04")) != INDEX_NONE;
	const double Waist = bFive ? FMath::Lerp(Pelvis.Z, Neck.Z, 0.275) : Spine.Z;
	Frame3.At = FVector(Pelvis.X, Pelvis.Y, Waist);

	std::vector<fit::BodyPoint> Points;
	std::vector<fit::P3> Tail;
	for (const USkeletalMeshComponent* const Mesh : Meshes)
	{
		if (!WornBeltRead(*Mesh, Ref, Rest, Frame3, Points, Tail) && Mesh == Lead)
		{
			return false;
		}
	}
	const double Scale = (Head.Z - Pelvis.Z) * Frame3.Metres / 0.60;
	const int BeltSize = fit::sizeOf(BridgeSource.IsValid() && BridgeSource->GetSim() ? BridgeSource->GetSim()->belts().stats(Belt.Def).size : 1.0f);
	// Over the root of a tail.
	const double Half = 0.5 * fit::beltSpec(BeltSize).high * FMath::Clamp(Scale, 0.8, 1.2);
	if (const double Lift = Tail.empty() ? 0.0 : fit::liftOver(Tail, Half + 0.004, 0.09); Lift > 0.0)
	{
		Frame3.At.Z += Lift / Frame3.Metres;
		for (fit::BodyPoint& P : Points)
		{
			P.at.z -= Lift;
		}
	}
	Belt.Points = static_cast<int32>(Points.size());
	Belt.Worn = fit::wear(Points, BeltSize, Scale);
	if (!Belt.Worn.valid())
	{
		UE_LOG(LogWornBelt, Warning, TEXT("No waist for a shield belt on %s (%d points)"), *Actor.GetName(), Belt.Points);
		return false;
	}
	const FMatrix Out = Frame3.Out();
	Belt.LeadBones.Reset();
	Belt.ToBone.Reset();
	for (const int Bone : Belt.Worn.bones)
	{
		Belt.LeadBones.Add(Bone);
		Belt.ToBone.Add(Out * Rest[Bone].ToMatrixWithScale().Inverse());
	}
	const FName Seat = TEXT("spine_02");
	Belt.SeatBone = Ref.FindBoneIndex(Seat);

	// Its parts, fastened to the spine.
	UProceduralMeshComponent* Skin = Belt.Skin.Get();
	if (Skin && Skin->GetAttachParent() != Lead)
	{
		Remove(Belt);
		Skin = nullptr;
		Belt.Worn = fit::wear(Points, BeltSize, Scale);
	}
	if (!Skin)
	{
		Skin = NewObject<UProceduralMeshComponent>(&Actor);
		Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Skin->SetCanEverAffectNavigation(false);
		Skin->bUseAsyncCooking = false;
		Skin->bReceivesDecals = false;
		Skin->SetupAttachment(Lead, Seat);
		Skin->SetUsingAbsoluteScale(true);
		Skin->RegisterComponent();
		Skin->SetWorldScale3D(FVector::OneVector);
		Skin->SetVisibility(false);
		Skin->LightingChannels = Lead->LightingChannels;
		Belt.Skin = Skin;
	}
	else
	{
		Skin->ClearAllMeshSections();
	}
	const std::vector<fit::UnitSpec>& Specs = fit::beltSpec(BeltSize).units;
	if (Belt.Units.Num() != static_cast<int32>(Specs.size()))
	{
		for (const fit::UnitSpec& Spec : Specs)
		{
			UStaticMeshComponent* const Unit = NewObject<UStaticMeshComponent>(&Actor);
			Unit->SetStaticMesh(UnitMesh(Spec.model));
			Unit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Unit->SetCanEverAffectNavigation(false);
			Unit->bReceivesDecals = false;
			Unit->SetupAttachment(Skin);
			Unit->RegisterComponent();
			Unit->SetVisibility(false);
			Unit->LightingChannels = Lead->LightingChannels;
			Belt.Units.Add(Unit);
		}
		Belt.Lamp = -1.0f;
	}
	return true;
}

void UWornBeltSubsystem::Place(ASimPawnActor& Actor, FBelt& Belt, bool bGiving)
{
	const USkeletalMeshComponent* const Lead = Belt.Lead.Get();
	UProceduralMeshComponent* const Skin = Belt.Skin.Get();
	FTransform Seat = Lead->GetBoneTransform(Belt.SeatBone);
	Seat.SetScale3D(FVector::OneVector);
	const FMatrix ToSkin = Seat.ToInverseMatrixWithScale() * WornBeltFlip;
	Belt.Moves.resize(static_cast<size_t>(Belt.LeadBones.Num()));
	for (int32 B = 0; B < Belt.LeadBones.Num(); ++B)
	{
		const FMatrix M = Belt.ToBone[B] * Lead->GetBoneTransform(Belt.LeadBones[B]).ToMatrixWithScale() * ToSkin;
		double* const Row = Belt.Moves[static_cast<size_t>(B)].m;
		for (int32 I = 0; I < 3; ++I)
		{
			for (int32 J = 0; J < 4; ++J)
			{
				Row[I * 4 + J] = M.M[J][I];
			}
		}
	}
	fit::pose(Belt.Worn, Belt.Moves, bGiving, Belt.Posed);
	fit::Skin3 Made;
	fit::strapMesh(Belt.Worn, Belt.Posed, Made);
	WornBeltSection(*Skin, 0, Made, StrapMaterial);
	if (!fit::beltSpec(Belt.Worn.size).cables.empty())
	{
		fit::cableMesh(Belt.Worn, Belt.Posed, Made);
		WornBeltSection(*Skin, 1, Made, StrapMaterial);
	}
	for (int32 U = 0; U < Belt.Units.Num() && U < static_cast<int32>(Belt.Posed.units.size()); ++U)
	{
		if (Belt.Units[U].IsValid())
		{
			Belt.Units[U]->SetRelativeTransform(WornBeltUnit(Belt.Posed.units[static_cast<size_t>(U)], Belt.Worn.scale));
		}
	}
}

// ---- when the field breaks ----

void UWornBeltSubsystem::Sputter(FBelt& Belt, float DeltaTime)
{
	// A broken belt spits a few sparks as it dies.
	if (Belt.Sputters > 0)
	{
		Belt.SputterIn -= DeltaTime;
		if (Belt.SputterIn <= 0.0f)
		{
			--Belt.Sputters;
			Belt.SputterIn = FMath::FRandRange(0.12f, 0.45f);
			UBlastFxSubsystem* const Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
			const TWeakObjectPtr<UStaticMeshComponent> Unit = Belt.Units.Num() > 0 ? Belt.Units[FMath::RandHelper(Belt.Units.Num())] : nullptr;
			if (Fx && Unit.IsValid())
			{
				const FVector At = Unit->GetComponentTransform().TransformPosition(FVector(FMath::FRandRange(-3.0f, 3.0f), 5.0f, FMath::FRandRange(-1.0f, 3.0f)));
				Fx->SpawnFx(UBlastFxSubsystem::EFx::ElectricArc, At, FMath::FRandRange(9.0f, 16.0f), 0.14f, FLinearColor(0.6f, 0.8f, 1.0f), 1.3f);
				if ((Belt.Sputters & 1) != 0)
				{
					Fx->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, At, 26.0f, 0.4f, FLinearColor(1.0f, 0.8f, 0.55f), 1.2f);
				}
			}
		}
	}
}

void UWornBeltSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (Event.type != colony::EventType::BeltBroken)
	{
		return;
	}
	USimSubsystem* const Bridge = BridgeSource.Get();
	const USimPawnSubsystem* const Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Bridge || !Pawns || !Bridge->IsEventOfViewedMap())
	{
		return;
	}
	ASimPawnActor* const Actor = Pawns->FindPawn(Event.thing);
	FBelt* const Belt = Actor ? Belts.Find(TObjectKey<ASimPawnActor>(Actor)) : nullptr;
	if (!Belt)
	{
		return;
	}
	Belt->BrokeAge = 0.0f;
	Belt->Sputters = 6;
	Belt->SputterIn = 0.10f;
}

// ---- for the smoke test ----

bool UWornBeltSubsystem::GetStats(const ASimPawnActor& Actor, FStats& Out) const
{
	const FBelt* const Belt = Belts.Find(TObjectKey<ASimPawnActor>(&Actor));
	if (!Belt)
	{
		return false;
	}
	Out.bWorn = Belt->Worn.valid();
	Out.bShown = Belt->Skin.IsValid() && Belt->Skin->IsVisible();
	Out.StrapCm = static_cast<float>(Belt->Worn.length * 100.0);
	Out.Scale = static_cast<float>(Belt->Worn.scale);
	for (const TWeakObjectPtr<UStaticMeshComponent>& Unit : Belt->Units)
	{
		Out.Units += Unit.IsValid() && Unit->GetStaticMesh() ? 1 : 0;
	}
	Out.Points = Belt->Points;
	if (Belt->Posed.spots.empty())
	{
		return true;
	}
	fit::P3 Middle;
	for (const fit::Frame3& Spot : Belt->Posed.spots)
	{
		Middle = fit::plus(Middle, Spot.at, 1.0 / static_cast<double>(Belt->Posed.spots.size()));
	}
	Out.OffSpineCm = static_cast<float>(FMath::Sqrt(fit::dot(Middle, Middle)) * 100.0);
	Out.DeepestCm = static_cast<float>(fit::deepest(Belt->Worn, Belt->Moves, Belt->Posed) * 100.0);
	return true;
}

int32 UWornBeltSubsystem::CountShown() const
{
	int32 Shown = 0;
	for (const TPair<TObjectKey<ASimPawnActor>, FBelt>& Pair : Belts)
	{
		Shown += Pair.Value.Skin.IsValid() && Pair.Value.Skin->IsVisible() ? 1 : 0;
	}
	return Shown;
}
