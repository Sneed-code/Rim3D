// Colonist mugshots for the colonist bar (docs/design/ui-layout.md "Colonists").
//
// Every picture is taken the same way (sneed, many times: "the mugshots on pawns are still bad and vary and have different
// angles"). The pawn in the world is never photographed: it walks, bends, turns its head, fights and stands in any light. A
// photo double is built instead, a second pawn actor with the colonist's looks and worn clothes, in a studio far under the
// map. Three rules make every picture alike, whatever the body, height or race:
//   1. The camera, lights and backdrop are fastened to the HEAD, not to the ground: straight in front of the face along the
//      head bone's own forward, so no idle, build or skeleton can tip or turn the face in the picture.
//   2. The head is measured on the drawn skin, sliders and an animal's head included: the eyes are at the middle of every
//      picture and the head fills the same share of it. Only ears or horns that stand above it move the camera back a little.
//   3. The studio is scaled with that measure, its lights too, so a small and a huge head get exactly the same light.
// A picture is taken again only when the colonist's looks or clothes change, and one that comes out blank is never shown.
#include "ColonyHudSubsystem.h"

#include "AnimationRuntime.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/MeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Animation/MorphTarget.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "TextureResource.h"

#include "FrameCost.h"
#include "PawnActor.h"
#include "PawnAnimInstance.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>

namespace
{
	constexpr int32 MugSize = 512;
	constexpr float MugFov = 20.0f;  // degrees
	/** The head fills this share of the picture: room for hair above it, the collar below. Its size is the larger of chin to
	 *  crown and nose to nape: on a person they are the same, a snake's or a lizard's head is flat but as long. */
	constexpr float MugHeadShare = 0.72f;
	/** Ears, horns or a frill above the crown may move the camera back by this much at most. */
	constexpr float MugWidestFrame = 1.30f;
	/** The studio's distances are for a picture this many cm across (an ordinary head); others scale it. */
	constexpr float MugStudioFrameCm = 32.0f;
	/** Where the bones say the head is when the mesh can't be read (a cooked build): its height and middle, cm at scale 1. */
	constexpr float MugHeadCm = 23.0f;
	constexpr float MugHeadMiddleCm = 5.0f;
	// Where the double stands: far under the map, away from the item picture studio (-420000) and the build menu's.
	const FVector MugStudioAt(0.0, 60000.0, -380000.0);
	// The double's first seconds: its body, hair, clothes and their soft bones build and settle.
	constexpr double MugSettleSeconds = 1.5;
	constexpr int32 MugSettleFrames = 12;  // and at least this many frames, however long one of them froze
	// After its textures were asked to stream in full, before the picture.
	constexpr double MugStreamSeconds = 0.5;
	// A look must hold still this long before it is photographed again (a slider being dragged, clothes going on one by one).
	constexpr double MugSteadySeconds = 1.0;
	// Taken anyway once this old (a body that never finishes building), seconds.
	constexpr double MugGiveUpSeconds = 15.0;
	/** The backdrop's paint: lit by the studio's lights it comes out a mid grey-green, so dark hair reads against it. */
	const FLinearColor MugBackdrop(0.48f, 0.56f, 0.54f, 1.0f);
	// The still pose: the neutral standing idle's first frame (the title stage's second choice).
	const TCHAR* const MugIdlePaths[] = {
		TEXT("/Game/Characters/UEFN_Mannequin/Animations/Idle/M_Neutral_Stand_Idle_Loop.M_Neutral_Stand_Idle_Loop"),
		TEXT("/Game/Rim3D/Generated/Animations/Mixamo/Longbow/A_ProLongbowUnarmedIdle01.A_ProLongbowUnarmedIdle01"),
	};

	TAutoConsoleVariable<float> GMugLight(
		TEXT("Hud.MugshotLight"), 1.0f, TEXT("Strength of the mugshot studio's lights (1 = key 9, fill 4, rim 5 candelas); read at each picture."), ECVF_Default);
	TAutoConsoleVariable<float> GMugExposure(
		TEXT("Hud.MugshotExposure"), 0.0f, TEXT("Exposure bias (stops) of the mugshot studio's fixed exposure; read at each picture."), ECVF_Default);

	/** The things a look or apparel change touches, so a mugshot is taken again when they change (and only then). The look
	 *  is hashed by what it is: View.looks is only its place in this snapshot's list, which moves whenever anyone with a look
	 *  arrives, leaves or dies (sneed 2026-12-03: "the mugshots update - it should not do this"). */
	uint64 MugLookSignature(const colony::Snapshot& Snapshot, const colony::ThingView& View)
	{
		uint64 Hash = 1469598103934665603ull;
		const auto Mix = [&Hash](uint64 Value) { Hash = (Hash ^ Value) * 1099511628211ull; };
		const auto MixText = [&Mix](const std::string& Text)
		{
			for (const char C : Text)
			{
				Mix(static_cast<uint8>(C));
			}
			Mix(0xFFu);
		};
		if (View.looks >= 0 && static_cast<size_t>(View.looks) < Snapshot.looks.size())
		{
			const colony::PawnLooksView& Look = Snapshot.looks[static_cast<size_t>(View.looks)];
			MixText(Look.creator);
			MixText(Look.hairStyle);
			MixText(Look.beard);
			Mix(static_cast<uint64>(Look.female ? 1 : 2));
			Mix(static_cast<uint64>(FMath::RoundToInt(Look.hair.r * 255.0f)) | (static_cast<uint64>(FMath::RoundToInt(Look.hair.g * 255.0f)) << 8) |
				(static_cast<uint64>(FMath::RoundToInt(Look.hair.b * 255.0f)) << 16));
			Mix(static_cast<uint64>(Look.tattoos.size() * 64 + Look.scars.size()));
		}
		for (uint32 Index = 0; Index < View.apparelCount; ++Index)
		{
			// What it is and what it is made of, never how worn it is: a scratch in a fight is no reason for a new picture.
			const colony::ApparelView& Piece = Snapshot.apparel[View.firstApparel + Index];
			Mix(static_cast<uint64>(Piece.def.value + 1));
			Mix(static_cast<uint64>(Piece.stuff.value + 1));
		}
		Mix(static_cast<uint64>(View.hideGear ? 7 : 3));
		for (size_t Slot = 0; Slot < View.look.looks.size(); ++Slot)
		{
			Mix((static_cast<uint64>(View.look.looks[Slot].value) << 8) | View.look.colours[Slot]);  // the outfit's look
		}
		return Hash;
	}

	uint64 MugTextHash(const FString& Text)
	{
		return static_cast<uint64>(GetTypeHash(Text)) * 0x9E3779B97F4A7C15ull + static_cast<uint64>(Text.Len());
	}

	/** The pawn actor is ready to be copied: its looks and clothes are on, and its MakeHuman body is built if it has one. */
	bool MugSourceReady(const ASimPawnActor& Actor)
	{
		if (!Actor.HasLooks() || !Actor.HasApparel())
		{
			return false;
		}
		return Actor.GetLooks().MakeHuman.IsEmpty() || Actor.GetMakeHumanMesh() != nullptr;
	}

	/** What the copy is built from: the sim's look and clothes, and the look the drawn pawn has on now. */
	uint64 MugSignature(const colony::Snapshot& Snapshot, const colony::ThingView& View, const ASimPawnActor& Actor)
	{
		return MugLookSignature(Snapshot, View) ^ MugTextHash(Actor.GetAppliedCreatorLook()) ^ (MugTextHash(Actor.GetLooks().MakeHuman) << 1);
	}

	/** The head's own axes in the world as it is posed now (X out of the face, Y to its right, Z out of the crown), from how
	 *  far the bone has turned since the bind pose, where every head looks straight ahead. */
	FTransform MugHeadFrame(const ASimPawnActor& Double, const USkeletalMeshComponent& Mesh, int32 HeadBone)
	{
		const FTransform Rest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Mesh.GetSkeletalMeshAsset()->GetRefSkeleton(), HeadBone);
		const FQuat Turned = Mesh.GetBoneQuaternion(TEXT("head"), EBoneSpaces::WorldSpace) * Rest.GetRotation().Inverse() * Mesh.GetComponentQuat().Inverse();
		return FTransform((Turned * Double.GetActorQuat()).GetNormalized(), Mesh.GetBoneLocation(TEXT("head")));
	}

	/** What of a mesh to measure. */
	enum class EMugPart : uint8
	{
		All,
		Skin,  // the person's own shape, not hair, eyes, teeth or lashes
		Eyes,
	};

	bool MugIsPart(const USkinnedMeshComponent& Mesh, int32 Slot, EMugPart Part)
	{
		if (Part == EMugPart::Eyes)
		{
			const TArray<FName> Slots = Mesh.GetMaterialSlotNames();
			const FString Name = Slots.IsValidIndex(Slot) ? Slots[Slot].ToString().ToLower() : FString();
			return Name.Contains(TEXT("high_poly")) || Name.Contains(TEXT("low_poly"));  // MakeHuman's eyes, as MakeHumanArt knows them
		}
		for (const UMaterialInterface* Material = Part == EMugPart::Skin ? Mesh.GetMaterial(Slot) : nullptr; Material;)
		{
			if (Material->GetName().Contains(TEXT("_Skin")))
			{
				return true;
			}
			const UMaterialInstance* Instance = Cast<UMaterialInstance>(Material);
			Material = Instance ? Instance->Parent.Get() : nullptr;
		}
		return Part == EMugPart::All;
	}

	/** Every drawn vertex of the mesh that belongs to the head (its bone or one that hangs on it), in Frame's axes, body and
	 *  face sliders included. An empty box if it has none, or keeps no copy to read (a cooked build). */
	FBox MugMeasureHead(const USkinnedMeshComponent& Mesh, const FTransform& Frame, EMugPart Part)
	{
		FBox Box(ForceInit);
		const USkeletalMesh* Asset = Cast<USkeletalMesh>(Mesh.GetSkinnedAsset());
		FSkeletalMeshRenderData* Data = Asset ? Asset->GetResourceForRendering() : nullptr;
		if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return Box;
		}
		FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		const uint32 Count = Positions.GetNumVertices();
		const TArray<FMatrix44f>& InvRef = Asset->GetRefBasesInvMatrix();
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		const int32 HeadBone = Ref.FindBoneIndex(TEXT("head"));
		if (HeadBone == INDEX_NONE || Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count || InvRef.Num() != Ref.GetNum())
		{
			return Box;
		}
		const FMatrix44f ToFrame(Frame.ToInverseMatrixWithScale());
		TArray<FMatrix44f> Skin;
		TArray<bool> OfHead;
		Skin.SetNum(Ref.GetNum());
		OfHead.SetNum(Ref.GetNum());
		for (int32 B = 0; B < Ref.GetNum(); ++B)
		{
			Skin[B] = InvRef[B] * FMatrix44f(Mesh.GetBoneTransform(B).ToMatrixWithScale()) * ToFrame;
			OfHead[B] = B == HeadBone || Ref.BoneIsChildOf(B, HeadBone);
		}
		TArray<FVector3f> Shaped;
		Shaped.SetNumUninitialized(Count);
		for (uint32 V = 0; V < Count; ++V)
		{
			Shaped[V] = Positions.VertexPosition(V);
		}
		// A part that follows the body's pose wears the body's sliders as morphs of its own (SyncGarmentMorphs).
		if (const USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(&Mesh))
		{
			for (const TObjectPtr<UMorphTarget>& Morph : Asset->GetMorphTargets())
			{
				const float W = Morph ? Skeletal->GetMorphTarget(Morph->GetFName()) : 0.0f;
				if (FMath::Abs(W) < 0.01f || Morph->GetMorphLODModels().Num() == 0)
				{
					continue;
				}
				for (const FMorphTargetDelta& Delta : Morph->GetMorphLODModels()[0].Vertices)
				{
					if (Delta.SourceIdx < Count)
					{
						Shaped[Delta.SourceIdx] += Delta.PositionDelta * W;
					}
				}
			}
		}
		const uint32 Influences = Weights.GetMaxBoneInfluences();
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			if (!MugIsPart(Mesh, Section.MaterialIndex, Part))
			{
				continue;
			}
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Count; ++V)
			{
				FVector3f P = FVector3f::ZeroVector;
				float Total = 0.0f;
				float Head = 0.0f;
				for (uint32 K = 0; K < Influences; ++K)
				{
					const float W = static_cast<float>(Weights.GetBoneWeight(V, K));
					const uint32 Local = Weights.GetBoneIndex(V, K);
					const int32 Bone = W > 0.0f && static_cast<int32>(Local) < Section.BoneMap.Num() ? Section.BoneMap[Local] : INDEX_NONE;
					if (!Skin.IsValidIndex(Bone))
					{
						continue;
					}
					P += FVector3f(Skin[Bone].TransformPosition(Shaped[V])) * W;
					Total += W;
					Head += OfHead[Bone] ? W : 0.0f;
				}
				// Mostly the head's: the throat and nape, shared with the neck, are left out.
				if (Total > 0.0f && Head >= 0.75f * Total)
				{
					Box += FVector(P / Total);
				}
			}
		}
		return Box;
	}

	/** What the camera is set up from. */
	struct FMugFrame
	{
		FTransform Head;                        // the head's axes, at the head bone
		FVector Middle = FVector::ZeroVector;   // between the eyes, in the middle of the head, world
		float FrameCm = MugStudioFrameCm;       // the picture's height at the head
		bool bMeasured = false;
	};

	FMugFrame MugFrameHead(const ASimPawnActor& Double)
	{
		FMugFrame Out;
		const float Scale = Double.GetBodyScale();
		const USkeletalMeshComponent* Mesh = Double.GetMakeHumanMesh() ? Double.GetMakeHumanMesh() : Double.GetBody();
		const int32 HeadBone = Mesh && Mesh->GetSkeletalMeshAsset() ? Mesh->GetBoneIndex(TEXT("head")) : INDEX_NONE;
		if (HeadBone == INDEX_NONE)
		{
			Out.Head = FTransform(Double.GetActorQuat(), Double.GetActorLocation() + FVector(0.0, 0.0, 155.0 * Scale));
			Out.Middle = Out.Head.TransformPosition(FVector(0.0, 0.0, MugHeadMiddleCm * Scale));
			Out.FrameCm = MugHeadCm * Scale / MugHeadShare;
			return Out;
		}
		Out.Head = MugHeadFrame(Double, *Mesh, HeadBone);
		const bool bPerson = Double.GetMakeHumanMesh() != nullptr;
		FBox Skin = MugMeasureHead(*Mesh, Out.Head, bPerson ? EMugPart::Skin : EMugPart::All);
		const FBox Eyes = bPerson ? MugMeasureHead(*Mesh, Out.Head, EMugPart::Eyes) : FBox(ForceInit);
		const auto Long = [](const FBox& Box) { return static_cast<float>(FMath::Max(Box.GetSize().Z, Box.GetSize().X)); };
		const float Measured = Skin.IsValid ? Long(Skin) / Scale : 0.0f;
		Out.bMeasured = Measured > 0.6f * MugHeadCm && Measured < 2.0f * MugHeadCm && (!bPerson || Eyes.IsValid);
		if (!Out.bMeasured)
		{
			UE_LOG(LogTemp, Warning, TEXT("Mugshot: the head of %s could not be measured (%.0f cm, eyes %s)"), *Mesh->GetSkeletalMeshAsset()->GetName(), Measured,
				Eyes.IsValid ? TEXT("found") : TEXT("not found"));
			const FVector Half(FVector(9.0, 8.0, 0.5 * MugHeadCm) * Scale);
			const FVector Guess(FVector(3.0, 0.0, MugHeadMiddleCm) * Scale);
			Skin = FBox(Guess - Half, Guess + Half);
		}
		FVector Centre = Skin.GetCenter();
		Centre.Z = Out.bMeasured && Eyes.IsValid ? Eyes.GetCenter().Z : Centre.Z;
		Out.Middle = Out.Head.TransformPosition(Centre);
		const float Plain = Long(Skin) / MugHeadShare;
		// What grows on the head beside its skin (an animal's ears, a crest, horns), never what is worn on it: a hat must not
		// change the picture's size.
		double Above = Skin.Max.Z;
		TInlineComponentArray<USkeletalMeshComponent*> Skinned(&Double);
		for (const USkeletalMeshComponent* Part : Skinned)
		{
			const bool bWorn = Double.GetWornMeshes().ContainsByPredicate([Part](const TObjectPtr<UMeshComponent>& Worn) { return Worn.Get() == Part; });
			if (Part == Mesh || Part == Double.GetBody() || bWorn || !Part->IsVisible() || !Part->GetSkeletalMeshAsset())
			{
				continue;
			}
			const FBox Grown = MugMeasureHead(*Part, Out.Head, EMugPart::All);
			Above = Grown.IsValid ? FMath::Max(Above, Grown.Max.Z) : Above;
		}
		for (const UStaticMeshComponent* Horn : Double.GetHorns())
		{
			if (Horn && Horn->IsVisible() && Horn->GetStaticMesh())
			{
				Above = FMath::Max(Above, Horn->GetStaticMesh()->GetBoundingBox().TransformBy(Horn->GetComponentTransform().GetRelativeTransform(Out.Head)).Max.Z);
			}
		}
		const float Needed = 2.0f * static_cast<float>(Above - Centre.Z) / 0.95f;
		Out.FrameCm = FMath::Clamp(Needed, Plain, Plain * MugWidestFrame);
		return Out;
	}

	bool MugReadPixels(UTextureRenderTarget2D& Target, TArray<FColor>& Out)
	{
		FTextureRenderTargetResource* Resource = Target.GameThread_GetRenderTargetResource();
		return Resource && Resource->ReadPixels(Out) && Out.Num() == Target.SizeX * Target.SizeY;
	}

	/** The pictures are kept in linear light; as numbers on a screen or in a file they read far too dark (10 for what is seen as 56). */
	void MugAsSeen(TArray<FColor>& Pixels)
	{
		for (FColor& P : Pixels)
		{
			const uint8 Alpha = P.A;
			P = FLinearColor(P.R / 255.0f, P.G / 255.0f, P.B / 255.0f).ToFColor(true);
			P.A = Alpha;
		}
	}

	/** Share of the middle of the picture where somebody stands: what differs from the same picture of the empty studio.
	 *  0 for a black shape (the black blanks sneed saw): neither is ever shown. */
	float MugFilledShare(const TArray<FColor>& Empty, const TArray<FColor>& Taken)
	{
		if (Empty.Num() != MugSize * MugSize || Taken.Num() != Empty.Num())
		{
			return 0.0f;
		}
		int32 Filled = 0;
		int32 Black = 0;
		int32 Counted = 0;
		for (int32 Y = MugSize / 4; Y < MugSize * 3 / 4; Y += 4)
		{
			for (int32 X = MugSize / 4; X < MugSize * 3 / 4; X += 4)
			{
				const FColor& A = Empty[Y * MugSize + X];
				const FColor& B = Taken[Y * MugSize + X];
				Filled += FMath::Abs(A.R - B.R) + FMath::Abs(A.G - B.G) + FMath::Abs(A.B - B.B) > 24 ? 1 : 0;
				Black += B.R + B.G + B.B < 9 ? 1 : 0;
				++Counted;
			}
		}
		return Black * 2 > Counted ? 0.0f : static_cast<float>(Filled) / static_cast<float>(Counted);
	}

	/** The mean colour of the picture's top left corner: backdrop in every picture, so it says whether the light was the same. */
	FVector MugCorner(const TArray<FColor>& Pixels)
	{
		FVector Sum = FVector::ZeroVector;
		constexpr int32 Side = 12;
		for (int32 Y = 0; Y < Side && Pixels.Num() == MugSize * MugSize; ++Y)
		{
			for (int32 X = 0; X < Side; ++X)
			{
				const FColor& P = Pixels[Y * MugSize + X];
				Sum += FVector(P.R, P.G, P.B);
			}
		}
		return Sum / static_cast<double>(Side * Side);
	}
}

UTexture* UColonyHudSubsystem::GetMugshot(colony::Entity Pawn) const
{
	const FMugshot* Found = Mugshots.Find(static_cast<uint32>(entt::to_integral(Pawn)));
	return Found && Found->Target ? Found->Target.Get() : nullptr;
}

int32 UColonyHudSubsystem::GetMugshotCount() const
{
	int32 Count = 0;
	for (const TPair<uint32, FMugshot>& Entry : Mugshots)
	{
		Count += Entry.Value.Target ? 1 : 0;
	}
	return Count;
}

UTexture* UColonyHudSubsystem::GetMugshotGrey(colony::Entity Pawn)
{
	FMugshot* Found = Mugshots.Find(static_cast<uint32>(entt::to_integral(Pawn)));
	if (!Found || !Found->Target)
	{
		return nullptr;
	}
	if (Found->Grey)
	{
		return Found->Grey.Get();
	}
	// Read the colour picture back once and keep a small grey copy (the bar draws it at about a fifth of its size, so 128
	// square, box-filtered, is as sharp as the picture and never sparkles).
	FTextureRenderTargetResource* Resource = Found->Target->GameThread_GetRenderTargetResource();
	TArray<FColor> Pixels;
	const int32 Size = Found->Target->SizeX;
	if (!Resource || Size <= 0 || Found->Target->SizeY != Size || !Resource->ReadPixels(Pixels) || Pixels.Num() != Size * Size)
	{
		return Found->Target.Get();
	}
	const int32 Out = FMath::Min(128, Size);
	const int32 Step = Size / Out;
	TArray<FColor> Small;
	Small.SetNumUninitialized(Out * Out);
	for (int32 Y = 0; Y < Out; ++Y)
	{
		for (int32 X = 0; X < Out; ++X)
		{
			float Sum = 0.0f;
			for (int32 DY = 0; DY < Step; ++DY)
			{
				for (int32 DX = 0; DX < Step; ++DX)
				{
					const FColor& P = Pixels[(Y * Step + DY) * Size + X * Step + DX];
					Sum += 0.299f * P.R + 0.587f * P.G + 0.114f * P.B;
				}
			}
			const uint8 Grey = static_cast<uint8>(FMath::Clamp(Sum / static_cast<float>(Step * Step), 0.0f, 255.0f));
			Small[Y * Out + X] = FColor(Grey, Grey, Grey, 255);
		}
	}
	MugAsSeen(Small);
	UTexture2D* Texture = UTexture2D::CreateTransient(Out, Out, PF_B8G8R8A8);
	if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.IsEmpty())
	{
		return Found->Target.Get();
	}
	void* Data = Texture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Small.GetData(), Small.Num() * sizeof(FColor));
	Texture->GetPlatformData()->Mips[0].BulkData.Unlock();
	Texture->SRGB = true;
	Texture->UpdateResource();
	Found->Grey = Texture;
	MugshotGreys.Add(Texture);
	return Texture;
}

void UColonyHudSubsystem::ResetMugshots()
{
	EndMugshotJob();
	Mugshots.Reset();
	MugshotTargets.Reset();
	MugshotGreys.Reset();
	bMugshotsDue = false;
}

void UColonyHudSubsystem::RetakeMugshots()
{
	// The old pictures stay up until the new ones are taken.
	for (TPair<uint32, FMugshot>& Entry : Mugshots)
	{
		Entry.Value.Signature = 0;
		Entry.Value.RetryAt = 0.0;
		Entry.Value.Failures = 0;
		Entry.Value.WantedSince = 0.0;
	}
	EndMugshotJob();
	NextMugshotCheck = 0.0;
	bMugshotsDue = true;
}

FString UColonyHudSubsystem::CheckMugshots() const
{
	FString Wrong;
	bool bFirst = true;
	FVector Corner = FVector::ZeroVector;
	for (const TPair<uint32, FMugshot>& Entry : Mugshots)
	{
		TArray<FColor> Pixels;
		if (!Entry.Value.Target || !MugReadPixels(*Entry.Value.Target, Pixels))
		{
			Wrong += FString::Printf(TEXT("%u has no picture; "), Entry.Key);
			continue;
		}
		if (!Entry.Value.bMeasured)
		{
			Wrong += FString::Printf(TEXT("%u's head could not be measured; "), Entry.Key);
		}
		MugAsSeen(Pixels);
		const FVector Now = MugCorner(Pixels);
		if (Now.GetMax() < 20.0)
		{
			Wrong += FString::Printf(TEXT("%u has a black backdrop (%s); "), Entry.Key, *Now.ToCompactString());
		}
		if (!bFirst && (Now - Corner).GetAbsMax() > 8.0)
		{
			Wrong += FString::Printf(TEXT("%u has another light: backdrop %s, the first %s; "), Entry.Key, *Now.ToCompactString(), *Corner.ToCompactString());
		}
		Corner = bFirst ? Now : Corner;
		bFirst = false;
	}
	return Wrong;
}

int32 UColonyHudSubsystem::SaveMugshots(const FString& Dir)
{
	IFileManager::Get().MakeDirectory(*Dir, true);
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	int32 Saved = 0;
	for (const TPair<uint32, FMugshot>& Entry : Mugshots)
	{
		UTextureRenderTarget2D* Target = Entry.Value.Target;
		FTextureRenderTargetResource* Resource = Target ? Target->GameThread_GetRenderTargetResource() : nullptr;
		TArray<FColor> Pixels;
		if (!Resource || !Resource->ReadPixels(Pixels) || Pixels.Num() != Target->SizeX * Target->SizeY)
		{
			continue;
		}
		MugAsSeen(Pixels);
		for (FColor& P : Pixels)
		{
			P.A = 255;
		}
		FString Name = FString::Printf(TEXT("pawn%u"), Entry.Key);
		if (Sim)
		{
			if (const colony::Colonist* Colonist = Sim->colonistOf(static_cast<colony::Entity>(Entry.Key)); Colonist && !Colonist->nickName.empty())
			{
				Name = FString(UTF8_TO_TCHAR(Colonist->nickName.c_str()));
			}
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Target->SizeX, Target->SizeY, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
		if (FFileHelper::SaveArrayToFile(Png, *FPaths::Combine(Dir, Name + TEXT(".png"))))
		{
			++Saved;
		}
	}
	return Saved;
}

void UColonyHudSubsystem::EndMugshotJob()
{
	if (MugshotDouble)
	{
		MugshotDouble->Destroy();
	}
	MugshotDouble = nullptr;
	MugshotJobKey = 0;
	MugshotJobFrames = 0;
	MugshotJobTries = 0;
	bMugshotPosed = false;
}

bool UColonyHudSubsystem::EnsureMugshotStudio()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	if (!MugshotActor)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		MugshotActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(MugStudioAt), Params);
		if (!MugshotActor)
		{
			return false;
		}
		USceneComponent* Root = NewObject<USceneComponent>(MugshotActor, TEXT("MugshotRoot"));
		MugshotActor->SetRootComponent(Root);
		Root->RegisterComponent();
		// The studio's lights (key from the front left and above, a softer fill from the front right, a rim from behind
		// above), lighting channel 2 only: the double is on that channel alone, so neither the sun, the moon, a lamp nor the
		// sky reaches it, and a face looks the same at noon and midnight, indoors and out. Placed and sized per picture.
		for (const TCHAR* Name : {TEXT("MugKey"), TEXT("MugFill"), TEXT("MugRim")})
		{
			UPointLightComponent* Light = NewObject<UPointLightComponent>(MugshotActor, Name);
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetupAttachment(Root);
			Light->SetIntensityUnits(ELightUnits::Candelas);
			Light->SetCastShadows(false);
			Light->LightingChannels.bChannel0 = false;
			Light->LightingChannels.bChannel2 = true;
			Light->RegisterComponent();
		}
		// The backdrop, a sheet behind the head that the same lights fall on: without one the picture's background came out
		// black and dark hair vanished in it (PC 2026-12-11).
		MugshotBackdrop = NewObject<UStaticMeshComponent>(MugshotActor, TEXT("MugBackdrop"));
		MugshotBackdrop->SetMobility(EComponentMobility::Movable);
		MugshotBackdrop->SetupAttachment(Root);
		MugshotBackdrop->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
		MugshotBackdrop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MugshotBackdrop->SetCastShadow(false);
		MugshotBackdrop->SetLightingChannels(false, false, true);
		MugshotBackdrop->SetVisibleInSceneCaptureOnly(true);
		MugshotBackdrop->RegisterComponent();
		if (UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			UMaterialInstanceDynamic* Backdrop = UMaterialInstanceDynamic::Create(Paint, MugshotBackdrop);
			Backdrop->SetVectorParameterValue(TEXT("Color"), MugBackdrop);
			MugshotBackdrop->SetMaterial(0, Backdrop);
		}

		MugshotCapture = NewObject<USceneCaptureComponent2D>(MugshotActor, TEXT("MugCapture"));
		MugshotCapture->SetupAttachment(Root);
		MugshotCapture->RegisterComponent();
		MugshotCapture->bCaptureEveryFrame = false;
		MugshotCapture->bCaptureOnMovement = false;
		MugshotCapture->FOVAngle = MugFov;
		MugshotCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		MugshotCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		MugshotCapture->ShowFlags.SetAtmosphere(false);
		MugshotCapture->ShowFlags.SetFog(false);
		MugshotCapture->ShowFlags.SetVolumetricFog(false);
		MugshotCapture->ShowFlags.SetMotionBlur(false);
		MugshotCapture->ShowFlags.SetEyeAdaptation(false);
		MugshotCapture->ShowFlags.SetBloom(false);
		MugshotCapture->ShowFlags.SetSkyLighting(false);
		MugshotCapture->ShowFlags.SetAmbientOcclusion(false);
		MugshotCapture->ShowFlags.SetDynamicShadows(false);
		MugshotCapture->ShowFlags.SetLensFlares(false);
		MugshotCapture->ShowFlags.SetDepthOfField(false);
		// Its own fixed exposure and no Lumen: nothing but the studio's three lights.
		FPostProcessSettings& Post = MugshotCapture->PostProcessSettings;
		MugshotCapture->PostProcessBlendWeight = 1.0f;
		Post.bOverride_AutoExposureMethod = true;
		Post.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
		Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		Post.AutoExposureApplyPhysicalCameraExposure = false;
		Post.bOverride_AutoExposureBias = true;
		Post.bOverride_LocalExposureHighlightContrastScale = true;
		Post.LocalExposureHighlightContrastScale = 1.0f;
		Post.bOverride_LocalExposureShadowContrastScale = true;
		Post.LocalExposureShadowContrastScale = 1.0f;
		Post.bOverride_DynamicGlobalIlluminationMethod = true;
		Post.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
		Post.bOverride_ReflectionMethod = true;
		Post.ReflectionMethod = EReflectionMethod::None;
		Post.bOverride_VignetteIntensity = true;
		Post.VignetteIntensity = 0.0f;
	}
	if (!MugshotScratch)
	{
		MugshotScratch = NewObject<UTextureRenderTarget2D>(this);
		MugshotScratch->RenderTargetFormat = RTF_RGBA8;
		MugshotScratch->ClearColor = FLinearColor::Black;
		MugshotScratch->InitAutoFormat(MugSize, MugSize);
		MugshotScratch->UpdateResourceImmediate(true);
	}
	return MugshotCapture != nullptr;
}

void UColonyHudSubsystem::UpdateMugshots(USimSubsystem& Bridge)
{
	RIM_FRAME_PART("portraits");
	// Only in the overseer view, where the colonist bar shows them (and never in the walking view's fights).
	if (!IsOverseerActive())
	{
		return;
	}
	if (MugshotJobKey != 0)
	{
		TickMugshotJob(Bridge);
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (Now < NextMugshotCheck)
	{
		return;
	}
	NextMugshotCheck = Now + 0.25;
	UWorld* World = GetWorld();
	USimPawnSubsystem* Pawns = World ? World->GetSubsystem<USimPawnSubsystem>() : nullptr;
	if (!Pawns || !Pawns->AreAssetsLoaded())
	{
		return;
	}
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	// One at a time: whoever has no picture yet before anyone whose clothes changed.
	uint32 Next = 0;
	bMugshotsDue = false;
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category != colony::ThingCategory::Pawn || View.dead || View.faction != 1 || !Sim.colonistOf(View.id))
		{
			continue;
		}
		const uint32 Key = static_cast<uint32>(entt::to_integral(View.id));
		const ASimPawnActor* Actor = Pawns->FindPawn(View.id);
		FMugshot& Shot = Mugshots.FindOrAdd(Key);
		if (!Actor || !MugSourceReady(*Actor))
		{
			bMugshotsDue = bMugshotsDue || !Shot.Target;
			continue;
		}
		const uint64 Signature = MugSignature(Snapshot, View, *Actor);
		if (Shot.Target && Shot.Signature == Signature)
		{
			Shot.WantedSince = 0.0;
			continue;
		}
		bMugshotsDue = true;
		if (Shot.Wanted != Signature || Shot.WantedSince <= 0.0)
		{
			Shot.Wanted = Signature;
			Shot.WantedSince = Now;
		}
		if (Now < Shot.RetryAt || (Shot.Target && Now - Shot.WantedSince < MugSteadySeconds))
		{
			continue;
		}
		if (!Shot.Target)
		{
			Next = Key;
			break;
		}
		Next = Next != 0 ? Next : Key;
	}
	if (Next != 0)
	{
		MugshotJobKey = Next;
		MugshotJobStarted = Now;
		MugshotJobReadyAt = 0.0;
		MugshotJobFrames = 0;
		MugshotJobTries = 0;
		bMugshotPosed = false;
		TickMugshotJob(Bridge);
	}
}

void UColonyHudSubsystem::TickMugshotJob(USimSubsystem& Bridge)
{
	UWorld* World = GetWorld();
	USimPawnSubsystem* Pawns = World ? World->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const colony::Entity Pawn = static_cast<colony::Entity>(MugshotJobKey);
	const ASimPawnActor* Source = Pawns ? Pawns->FindPawn(Pawn) : nullptr;
	const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Pawn);
	if (!Source || !View || View->dead || !MugSourceReady(*Source) || !EnsureMugshotStudio() ||
		(MugshotDouble && MugshotDouble->GetLooks().MakeHuman != Source->GetLooks().MakeHuman))
	{
		EndMugshotJob();  // gone, or another body altogether: looked at again at the next check
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (!MugshotDouble)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		MugshotDouble = World->SpawnActor<ASimPawnActor>(MugStudioAt, FRotator::ZeroRotator, Params);
		if (!MugshotDouble)
		{
			EndMugshotJob();
			return;
		}
		MugshotDouble->Setup(*Pawns, colony::kNoEntity, 400.0f, false);
		MugshotDouble->SetDetail(ESimPawnDetail::Full, 0.0f);
		MugshotDouble->ApplyLooks(*Pawns, Source->GetLooks());
		MugshotJobStarted = Now;
	}
	++MugshotJobFrames;
	ASimPawnActor& Double = *MugshotDouble;
	const bool bMannequin = Source->GetLooks().MakeHuman.IsEmpty();
	Double.SetActorLocationAndRotation(MugStudioAt, FRotator::ZeroRotator);
	// The creator look carries everything a body can be: sliders, hair, a race's or an animal's head, wings.
	if (!Source->GetAppliedCreatorLook().IsEmpty())
	{
		Double.ApplyCreatorLook(Source->GetAppliedCreatorLook());
	}
	const bool bBody = Double.GetMakeHumanMesh() != nullptr || bMannequin;
	if (bBody && (!Double.HasApparel() || Double.GetApparelKey() != Source->GetApparelKey()))
	{
		Double.ApplyApparel(*Pawns, Source->GetApparel(), Source->GetApparelKey());
	}
	Double.SyncGarmentMorphs();
	Double.UpdateGarmentBends();
	// Drawn only into the studio's camera, never on screen: a body that poses only when it is rendered never would, and one
	// with no pose draws nothing (the black pictures of the colonists without a MakeHuman body, PC 2026-12-11).
	{
		TInlineComponentArray<USkeletalMeshComponent*> Skinned(&Double);
		for (USkeletalMeshComponent* Skin : Skinned)
		{
			Skin->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
		if (bMannequin && Double.GetBody() && !Double.GetBody()->IsVisible())
		{
			Double.GetBody()->SetVisibility(true, false);
		}
	}
	// Standing still: no walk, no turn, no hit layer, the neutral idle held at its first frame (no breath, no weight shift).
	// Its face is the creator look's own at rest; pain, anger, talk and blinks only ever play on the pawn in the world.
	if (USimPawnAnimInstance* Anim = Double.GetAnim())
	{
		FSimPawnAnimInputs& In = Anim->Inputs;
		In.Location = MugStudioAt;
		In.Yaw = 0.0f;
		In.Velocity = FVector::ZeroVector;
		In.CruiseSpeed = 400.0f;
		In.Detail = ESimPawnDetail::Full;
		In.bTeleported = !bMugshotPosed;
		In.bHoldFacing = false;
		In.bStandTwist = false;
		In.bTurnFeet = false;
		In.bLegsFromClip = false;
		In.bHitLayer = false;
		In.Route.Reset();
		if (!bMugshotPosed && bBody)
		{
			for (const TCHAR* Path : MugIdlePaths)
			{
				UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
				if (!Clip || Clip->GetPlayLength() <= 0.1f)
				{
					continue;
				}
				if (UAnimMontage* Montage = Anim->PlaySlotAnimationAsDynamicMontage(Clip, FAnimSlotGroup::DefaultSlotName, 0.0f, 0.0f, 1.0f, 100000))
				{
					Anim->Montage_SetPosition(Montage, 0.0f);
					Anim->Montage_Pause(Montage);
				}
				break;
			}
			bMugshotPosed = true;  // no clip: the animation's own standing pose
		}
	}
	// Seen by the studio's lights alone, and only by the studio's camera.
	TArray<AActor*> Shown;
	Double.GetAttachedActors(Shown, true, true);
	Shown.Add(&Double);
	for (AActor* Actor : Shown)
	{
		TInlineComponentArray<UPrimitiveComponent*> Parts(Actor);
		for (UPrimitiveComponent* Part : Parts)
		{
			if (Part->LightingChannels.bChannel0 || !Part->LightingChannels.bChannel2)
			{
				Part->SetLightingChannels(false, false, true);
			}
			if (!Part->bVisibleInSceneCaptureOnly)
			{
				Part->SetVisibleInSceneCaptureOnly(true);
			}
		}
	}

	// Built and settled: body, look and clothes on, a moment for hair and soft bones to come to rest, then the textures
	// streamed in full.
	const double Age = Now - MugshotJobStarted;
	const bool bBuilt = bBody && Double.HasApparel() && Double.GetApparelKey() == Source->GetApparelKey() &&
		(Source->GetAppliedCreatorLook().IsEmpty() || Double.GetAppliedCreatorLook() == Source->GetAppliedCreatorLook());
	if ((!bBuilt && Age < MugGiveUpSeconds) || Age < MugSettleSeconds || MugshotJobFrames < MugSettleFrames)
	{
		return;
	}
	if (MugshotJobReadyAt <= 0.0)
	{
		MugshotJobReadyAt = Now;
		Double.PrestreamTextures(5.0f, true);
		return;
	}
	if (Now - MugshotJobReadyAt < MugStreamSeconds)
	{
		return;
	}

	// The studio round the head: everything along the head's own axes and in its own size.
	const FMugFrame Frame = MugFrameHead(Double);
	const FVector Ahead = Frame.Head.GetUnitAxis(EAxis::X);
	const FVector Right = Frame.Head.GetUnitAxis(EAxis::Y);
	const FVector Up = Frame.Head.GetUnitAxis(EAxis::Z);
	const float Size = Frame.FrameCm / MugStudioFrameCm;
	const float Distance = 0.5f * Frame.FrameCm / FMath::Tan(FMath::DegreesToRadians(0.5f * MugFov));
	MugshotCapture->SetWorldLocationAndRotation(Frame.Middle + Ahead * Distance, FRotationMatrix::MakeFromXZ(-Ahead, Up).ToQuat());
	MugshotBackdrop->SetWorldLocationAndRotation(Frame.Middle - Ahead * (330.0f * Size), FRotationMatrix::MakeFromZX(Ahead, Up).ToQuat());
	MugshotBackdrop->SetWorldScale3D(FVector(12.0 * Size));  // a sheet of 1 m
	const float LightScale = FMath::Max(0.0f, GMugLight.GetValueOnGameThread());
	const auto Place = [&](UPointLightComponent& Light, float Forward, float Side, float Above, float Candelas, float Reach)
	{
		Light.SetWorldLocation(Frame.Middle + (Ahead * Forward + Right * Side + Up * Above) * Size);
		Light.SetIntensity(Candelas * LightScale * Size * Size);  // as far away as the head is large: the same light on it
		Light.SetAttenuationRadius(Reach * Size);
		Light.SetSourceRadius(25.0f * Size);
		Light.SetSoftSourceRadius(40.0f * Size);
	};
	TInlineComponentArray<UPointLightComponent*> Lights(MugshotActor);
	for (UPointLightComponent* Light : Lights)
	{
		const FString Name = Light->GetName();
		if (Name == TEXT("MugKey"))
		{
			Place(*Light, 110.0f, -80.0f, 60.0f, 9.0f, 900.0f);
		}
		else if (Name == TEXT("MugFill"))
		{
			Place(*Light, 120.0f, 100.0f, 10.0f, 4.0f, 900.0f);
		}
		else if (Name == TEXT("MugRim"))
		{
			Place(*Light, -90.0f, 50.0f, 70.0f, 5.0f, 220.0f);  // not as far as the backdrop
		}
	}
	MugshotCapture->PostProcessSettings.AutoExposureBias = GMugExposure.GetValueOnGameThread();

	// The empty studio first, then the double, both into the scratch picture: what differs is the colonist. A blank (nothing
	// drawn, or black) is never shown, it is tried again.
	TArray<FColor> Empty;
	TArray<FColor> Taken;
	MugshotCapture->TextureTarget = MugshotScratch;
	MugshotCapture->ShowOnlyActors.Reset();
	MugshotCapture->ShowOnlyActors.Add(MugshotActor);
	MugshotCapture->CaptureScene();
	const bool bRead = MugReadPixels(*MugshotScratch, Empty);
	for (AActor* Actor : Shown)
	{
		MugshotCapture->ShowOnlyActors.Add(Actor);
	}
	MugshotCapture->CaptureScene();
	const float Filled = bRead && MugReadPixels(*MugshotScratch, Taken) ? MugFilledShare(Empty, Taken) : 0.0f;
	FMugshot& Shot = Mugshots.FindOrAdd(MugshotJobKey);
	if (Filled < 0.2f)
	{
		++MugshotJobTries;
		UE_LOG(LogTemp, Warning, TEXT("Mugshot of %u came out blank (%.0f%% filled), try %d: %s, head at %s, %s, %.0f cm across"), MugshotJobKey,
			Filled * 100.0f, MugshotJobTries, bMannequin ? TEXT("mannequin") : *Source->GetLooks().MakeHuman, *Frame.Middle.ToCompactString(),
			Frame.bMeasured ? TEXT("measured") : TEXT("not measured"), Frame.FrameCm);
		if (MugshotJobTries < 6)
		{
			MugshotJobReadyAt = Now;  // half a second and again
			return;
		}
		Shot.Failures += 1;
		Shot.RetryAt = Now + 20.0 * Shot.Failures;
		EndMugshotJob();
		return;
	}
	if (!Shot.Target)
	{
		UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(this);
		Target->RenderTargetFormat = RTF_RGBA8;
		Target->ClearColor = FLinearColor::Black;
		// Mips: the portrait is drawn at about a fifth of the picture's size, which without them sparkles (PC 2026-11-26).
		Target->bAutoGenerateMips = true;
		Target->MipsSamplerFilter = TF_Trilinear;
		Target->InitAutoFormat(MugSize, MugSize);
		Target->UpdateResourceImmediate(true);
		Shot.Target = Target;
		MugshotTargets.Add(Target);
	}
	// The double holds still, so the same picture again, now into the colonist's own.
	MugshotCapture->TextureTarget = Shot.Target;
	MugshotCapture->CaptureScene();
	Shot.Grey = nullptr;
	// The double followed the colonist to this moment, so it is a picture of the look as it is now.
	Shot.Signature = MugSignature(Bridge.GetCurrentSnapshot(), *View, *Source);
	Shot.WantedSince = 0.0;
	Shot.bMeasured = Frame.bMeasured;
	Shot.Failures = 0;
	Shot.RetryAt = 0.0;
	++Stats.MugshotsMade;
	UE_LOG(LogTemp, Display, TEXT("Mugshot of %u taken (%.0f%% filled, %.0f cm across, head tipped %.0f degrees in the pose, %.1f s)"), MugshotJobKey, Filled * 100.0f,
		Frame.FrameCm, FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Ahead.Z, -1.0, 1.0))), Now - MugshotJobStarted);
	EndMugshotJob();
	NextMugshotCheck = 0.0;  // the next one at once
}

namespace
{
	FAutoConsoleCommandWithWorld GMugRetakeCommand(TEXT("Hud.RetakeMugshots"), TEXT("Takes every colonist's mugshot again."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr)
			{
				Hud->RetakeMugshots();
			}
		}));
	FAutoConsoleCommandWithWorld GMugSaveCommand(TEXT("Hud.SaveMugshots"), TEXT("Writes every colonist's mugshot to Saved/Mugshots/<name>.png."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr)
			{
				const int32 Saved = Hud->SaveMugshots(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Mugshots")));
				UE_LOG(LogTemp, Display, TEXT("Saved %d mugshots"), Saved);
			}
		}));
}
