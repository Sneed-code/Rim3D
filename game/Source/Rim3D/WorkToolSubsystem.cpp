#include "WorkToolSubsystem.h"

#include "AnimationRuntime.h"
#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Exhale.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/WorkMotions.h"
#include "ColonySim/WorkTools.h"

#include "BlastFxSubsystem.h"
#include "CarriedThings.h"
#include "FaceHold.h"
#include "FrameCost.h"
#include "HoldDraw.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "VisualMesh.h"
#include "WeaponDrawSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorkTools, Log, All);

namespace
{
	/** A long tool in both fists: from the one fist's own frame to the line through the two, the more the further apart they
	 *  are (hands that come together on the handle leave no line to go by). bLeftHead: its head is beyond the left fist. */
	void WorkAlongBothFists(const USkeletalMeshComponent* Mesh, bool bLeftHead, FTransform& Fist)
	{
		FTransform Other;
		if (!HoldDraw::BladeFrame(Mesh, false, Other))
		{
			return;
		}
		const FVector Line = bLeftHead ? Other.GetLocation() - Fist.GetLocation() : Fist.GetLocation() - Other.GetLocation();
		const double Gap = Line.Size();
		const double Share = FMath::SmoothStep(8.0, 20.0, Gap);
		if (Share <= 0.0)
		{
			return;
		}
		const FVector Own = Fist.GetUnitAxis(EAxis::X);
		FVector X = FMath::Lerp(Own, Line / Gap, Share).GetSafeNormal();
		if (X.IsNearlyZero())
		{
			X = Line / Gap;
		}
		FVector Grip = Fist.GetLocation();
		if (!bLeftHead)
		{
			// The handle ends about 10 cm behind the grip: slid back so the hand behind is on it too.
			Grip -= X * FMath::Clamp((Gap - 8.0) * Share, 0.0, 15.0);
		}
		Fist = FTransform(FRotationMatrix::MakeFromXZ(X, Fist.GetUnitAxis(EAxis::Z)).ToQuat(), Grip);
	}

	TAutoConsoleVariable<int32> GWorkTools(TEXT("Work.Tools"), 1,
		TEXT("1 draws the tool and plays the work clip while a pawn fells, mines, builds or digs; 0 off."));
	TAutoConsoleVariable<int32> GWorkChopClip(TEXT("Work.ChopClip"), 0,
		TEXT("Which chopping clip: 0 the two-handed mocap chop (A_ChopAxe), 1 Mixamo's horizontal axe swing."));
	TAutoConsoleVariable<int32> GWorkBuildLowClip(TEXT("Work.BuildLowClip"), 0,
		TEXT("Low building: 0 the low one-handed blow (hammering at the ground), 1 kneeling with the hands at work."));
	TAutoConsoleVariable<int32> GWorkMocap(TEXT("Work.Mocap"), 1,
		TEXT("1 works with the motion-capture clips (data/defs/Motions) where there is one; 0 the older clips."));
	TAutoConsoleVariable<float> GWorkChopRate(TEXT("Work.ChopRate"), 1.0f, TEXT("Play rate of the chopping and punching clips."));
	TAutoConsoleVariable<float> GWorkMineRate(TEXT("Work.MineRate"), 0.9f, TEXT("Play rate of the mining clip."));
	TAutoConsoleVariable<float> GWorkBuildRate(TEXT("Work.BuildRate"), 0.8f, TEXT("Play rate of the building and digging clips."));
	TAutoConsoleVariable<float> GWorkAxeRoll(TEXT("Work.AxeRoll"), 0.0f, TEXT("Degrees the tool is rolled about its handle in the fist."));
	TAutoConsoleVariable<float> GWorkAxePitch(TEXT("Work.AxePitch"), 0.0f, TEXT("Degrees the tool is pitched in the fist."));
	TAutoConsoleVariable<float> GWorkAxeYaw(TEXT("Work.AxeYaw"), 0.0f, TEXT("Degrees the tool is turned in the fist."));

	const TCHAR* const WorkSolidMaterialPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");
	const TCHAR* const WorkChopAxePath = TEXT("/Game/Rim3D/Generated/Animations/ChopAxe/A_ChopAxe.A_ChopAxe");

	FString WorkMixamoPath(const TCHAR* Category, const TCHAR* Name)
	{
		return FString::Printf(TEXT("/Game/Rim3D/Generated/Animations/Mixamo/%s/A_%s.A_%s"), Category, Name, Name);
	}
}

bool UWorkToolSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWorkToolSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorkToolSubsystem, STATGROUP_Tickables);
}

void UWorkToolSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	BridgeSource = Collection.InitializeDependency<USimSubsystem>();
	Collection.InitializeDependency<USimPawnSubsystem>();
}

void UWorkToolSubsystem::Deinitialize()
{
	for (const TPair<TWeakObjectPtr<ASimPawnActor>, TWeakObjectPtr<UStaticMeshComponent>>& Pair : Axes)
	{
		if (Pair.Value.IsValid())
		{
			Pair.Value->DestroyComponent();
		}
	}
	Axes.Reset();
	for (TPair<TWeakObjectPtr<ASimPawnActor>, FWeldKit>& Pair : Welders)
	{
		EndWelder(Pair.Value);
	}
	Welders.Reset();
	Super::Deinitialize();
}

UStaticMeshComponent* UWorkToolSubsystem::GetAxe(const ASimPawnActor* Actor) const
{
	for (const TPair<TWeakObjectPtr<ASimPawnActor>, TWeakObjectPtr<UStaticMeshComponent>>& Pair : Axes)
	{
		if (Pair.Key.Get() == Actor)
		{
			return Pair.Value.Get();
		}
	}
	return nullptr;
}

UWorkToolSubsystem::EWork UWorkToolSubsystem::WorkOf(const colony::ThingView& View)
{
	using colony::JobType;
	if (View.downed || View.dead || View.drafted)
	{
		return EWork::None;
	}
	if (View.motionTool)
	{
		return EWork::Held;
	}
	if (View.felling)
	{
		return EWork::Fell;
	}
	if (View.job == JobType::CleanFilth && View.motion >= 0)
	{
		return EWork::Sweep;
	}
	if (!View.atWork)
	{
		// A toolkit tool out at a bench, a crop, a patient or the butcher table: just the tool in the fist.
		return View.toolkitTool != 0 ? EWork::HandTool : EWork::None;
	}
	switch (View.job)
	{
		case JobType::Mine: return EWork::Mine;
		case JobType::BuildFrame: return View.workHigh ? EWork::BuildHigh : EWork::BuildLow;
		case JobType::Deconstruct:
		case JobType::AffectRoof:
		case JobType::StringWire:
		case JobType::WireWork:
		case JobType::HangBunting:
		case JobType::WindowWork: return EWork::BuildHigh;
		case JobType::RepairBuilding: return EWork::BuildLow;
		case JobType::RemoveFloor: return EWork::BuildLow;
		case JobType::Earthworks:
		case JobType::GraveWork: return EWork::Dig;
		default: return View.toolkitTool != 0 ? EWork::HandTool : EWork::None;
	}
}

bool UWorkToolSubsystem::UsesWorkLoop(const colony::ThingView& View)
{
	return GWorkTools.GetValueOnGameThread() != 0 && WorkOf(View) != EWork::None;
}

UStaticMesh* UWorkToolSubsystem::PartsMesh(const char* Path)
{
	const FString Key = FString(TEXT("parts:")) + UTF8_TO_TCHAR(Path);
	if (const TObjectPtr<UStaticMesh>* Found = Meshes.Find(Key))
	{
		return *Found;
	}
	if (MeshesTried.Contains(Key))
	{
		return nullptr;
	}
	MeshesTried.Add(Key);
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
	const colony::Def* Tools = Defs ? Defs->find("Rules", "WorkTools") : nullptr;
	if (!Solid)
	{
		Solid = LoadObject<UMaterialInterface>(nullptr, WorkSolidMaterialPath);
	}
	if (!Tools || !Solid)
	{
		return nullptr;
	}
	TArray<VisualMesh::FPart> Parts;
	VisualMesh::ReadParts(*Tools, Path, FVector2f(100.0f, 100.0f), Parts);
	if (Parts.IsEmpty())
	{
		UE_LOG(LogWorkTools, Warning, TEXT("WorkTools has no %hs.parts: that tool is not drawn"), Path);
		return nullptr;
	}
	UStaticMesh* Mesh = VisualMesh::MakeMesh(this, Solid, Parts, VisualMesh::EPartSet::All, nullptr, false);
	Meshes.Add(Key, Mesh);
	return Mesh;
}

UStaticMesh* UWorkToolSubsystem::ToolkitMesh(uint8 Tool)
{
	const char* Name = colony::toolkitToolName(static_cast<colony::ToolkitTool>(Tool));
	if (!Name || !*Name)
	{
		return nullptr;
	}
	const FString Key = FString(TEXT("toolkit:")) + UTF8_TO_TCHAR(Name);
	if (const TObjectPtr<UStaticMesh>* Found = Meshes.Find(Key))
	{
		return *Found;
	}
	if (MeshesTried.Contains(Key))
	{
		return nullptr;
	}
	MeshesTried.Add(Key);
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
	const colony::Def* Tools = Defs ? Defs->find("Rules", "WorkTools") : nullptr;
	if (!Tools)
	{
		return nullptr;
	}
	const std::string Visual = std::string("toolkitTools.") + Name + ".visual";
	UStaticMesh* Mesh = nullptr;
	const std::string MeshPath = Tools->text((Visual + ".mesh").c_str());
	if (!MeshPath.empty())
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(MeshPath.c_str()));
	}
	if (!Mesh)
	{
		// Not imported on this machine yet (art step codex-art): its parts.
		if (!Solid)
		{
			Solid = LoadObject<UMaterialInterface>(nullptr, WorkSolidMaterialPath);
		}
		TArray<VisualMesh::FPart> Parts;
		VisualMesh::ReadParts(*Tools, Visual.c_str(), FVector2f(100.0f, 100.0f), Parts);
		Mesh = Solid && !Parts.IsEmpty() ? VisualMesh::MakeMesh(this, Solid, Parts, VisualMesh::EPartSet::All, nullptr, false) : nullptr;
	}
	if (Mesh)
	{
		Meshes.Add(Key, Mesh);
	}
	return Mesh;
}

UStaticMesh* UWorkToolSubsystem::ToolMesh(const colony::ThingView& View, EWork Work, bool& bFlip)
{
	bFlip = false;
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
	if (View.welding)
	{
		// Welding: the blowtorch, toolkit or not (cosmetic).
		if (UStaticMesh* Torch = ToolkitMesh(static_cast<uint8>(colony::ToolkitTool::Blowtorch)))
		{
			return Torch;
		}
	}
	if (View.toolkitTool != 0)
	{
		// The toolkit's tool for this job (the sim picks it), when there is a model or parts for it.
		if (UStaticMesh* Kit = ToolkitMesh(View.toolkitTool))
		{
			return Kit;
		}
	}
	switch (Work)
	{
		case EWork::BuildLow:
		case EWork::BuildHigh:
			return PartsMesh("buildHammer.visual");
		case EWork::Dig:
		case EWork::Sweep:
		case EWork::None:
		case EWork::Held:
		case EWork::HandTool:
			return nullptr;
		default:
			break;
	}
	const colony::WorkToolKind Kind = static_cast<colony::WorkToolKind>(View.workTool);
	if (Kind == colony::WorkToolKind::Toolkit)
	{
		// No Mineaxe: the toolkit's hatchet on a tree, its hammer on rock.
		UStaticMesh* Kit = ToolkitMesh(static_cast<uint8>(Work == EWork::Mine ? colony::ToolkitTool::Hammer : colony::ToolkitTool::Hatchet));
		return Kit ? Kit : PartsMesh(Work == EWork::Mine ? "buildHammer.visual" : "fellingAxe.visual");
	}
	if (Kind == colony::WorkToolKind::Hands)
	{
		// Fists on a tree; a stone picked up off the ground on rock.
		return Work == EWork::Mine ? PartsMesh("handStone.visual") : nullptr;
	}
	if (!Defs || !View.workToolDef.valid())
	{
		return PartsMesh("fellingAxe.visual");
	}
	if (Kind == colony::WorkToolKind::Melee)
	{
		UWeaponDrawSubsystem* Weapons = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
		UStaticMesh* Weapon = Weapons ? Weapons->GetWeaponMesh(View.workToolDef) : nullptr;
		return Weapon ? Weapon : PartsMesh("fellingAxe.visual");
	}
	// A Mineaxe: the axe bit hangs down (-z) in the fist; on rock it is turned over so the pick strikes.
	bFlip = Work == EWork::Mine;
	const colony::Def& Def = Defs->get(View.workToolDef);
	const FString Key = FString(TEXT("def:")) + UTF8_TO_TCHAR(Def.defName().c_str());
	if (const TObjectPtr<UStaticMesh>* Found = Meshes.Find(Key))
	{
		return *Found;
	}
	if (!MeshesTried.Contains(Key))
	{
		MeshesTried.Add(Key);
		UStaticMesh* Mesh = nullptr;
		const std::string Path = Def.text("visual.mesh");
		if (!Path.empty())
		{
			Mesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Path.c_str()));
		}
		if (!Mesh)
		{
			// Not imported on this machine yet (art step codex-art): its parts.
			if (!Solid)
			{
				Solid = LoadObject<UMaterialInterface>(nullptr, WorkSolidMaterialPath);
			}
			TArray<VisualMesh::FPart> Parts;
			VisualMesh::ReadParts(Def, "visual", FVector2f(100.0f, 100.0f), Parts);
			Mesh = Solid && !Parts.IsEmpty() ? VisualMesh::MakeMesh(this, Solid, Parts, VisualMesh::EPartSet::All, nullptr, false) : nullptr;
		}
		if (Mesh)
		{
			Meshes.Add(Key, Mesh);
		}
		return Mesh;
	}
	return nullptr;
}

UAnimSequence* UWorkToolSubsystem::LoadClip(const FString& Path)
{
	if (const TObjectPtr<UAnimSequence>* Found = Clips.Find(Path))
	{
		return *Found;
	}
	if (ClipsTried.Contains(Path))
	{
		return nullptr;
	}
	ClipsTried.Add(Path);
	UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *Path);
	if (!Clip)
	{
		UE_LOG(LogWorkTools, Warning, TEXT("No work clip at %s (MakeHumanArt -Clips makes it): that work plays no clip"), *Path);
		return nullptr;
	}
	Clips.Add(Path, Clip);
	return Clip;
}

UStaticMesh* UWorkToolSubsystem::MotionToolMesh(const std::string& Name, float& TipCm, const char* Look)
{
	TipCm = 0.0f;
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
	const colony::Def* Tools = Defs ? Defs->find("Rules", "WorkTools") : nullptr;
	if (!Tools || Name.empty())
	{
		return nullptr;
	}
	const std::string At = "motionTools." + Name;
	TipCm = static_cast<float>(Tools->number((At + ".tipM").c_str(), 0.0)) * 100.0f;
	if (const std::string Kit = Tools->text((At + ".kit").c_str()); !Kit.empty())
	{
		return ToolkitMesh(static_cast<uint8>(colony::toolkitToolFromName(Kit)));
	}
	const FString Key = FString(TEXT("motion:")) + UTF8_TO_TCHAR((Name + "." + Look).c_str());
	if (const TObjectPtr<UStaticMesh>* Found = Meshes.Find(Key))
	{
		return *Found;
	}
	if (MeshesTried.Contains(Key))
	{
		return nullptr;
	}
	MeshesTried.Add(Key);
	const std::string Path = Tools->text((At + "." + Look + ".mesh").c_str());
	UStaticMesh* Mesh = Path.empty() ? nullptr : LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Path.c_str()));
	if (Mesh)
	{
		Meshes.Add(Key, Mesh);
	}
	return Mesh;
}

bool UWorkToolSubsystem::PlaceHeld(const ASimPawnActor& Actor, const colony::ThingView& View, UStaticMesh*& OutMesh, FTransform& Fist)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
	if (!Bridge || !Pawns || !Mesh || View.motion < 0)
	{
		return false;
	}
	const std::vector<colony::MotionView>& Motions = Bridge->GetCurrentSnapshot().motions;
	const colony::MotionView* At = static_cast<size_t>(View.motion) < Motions.size() ? &Motions[static_cast<size_t>(View.motion)] : nullptr;
	const colony::WorkMotion* Motion = At ? Pawns->GetMotionBook().find(At->def) : nullptr;
	if (!Motion || Actor.GetMotionTrack().playing() != Motion->def || !Pawns->GetMotionClip(Motion->main))
	{
		return false;
	}
	float TipCm = 0.0f;
	const colony::MotionBook& Book = Pawns->GetMotionBook();
	const int32 Playing = Actor.GetMotionTrack().now().take;
	const bool bTake = Playing >= 0 && static_cast<size_t>(Playing) < Book.takes.size();
	const std::string Row = FaceHold::RowFor(Bridge->GetDefs().get(), bTake ? FaceHold::ToolOf(*Motion, Book.takes[static_cast<size_t>(Playing)]) : Motion->tool, static_cast<uint32>(entt::to_integral(View.id)));
	OutMesh = MotionToolMesh(Row, TipCm);
	FTransform Other;
	if (!OutMesh || !HoldDraw::BladeFrame(Mesh, true, Fist) || !HoldDraw::BladeFrame(Mesh, false, Other))
	{
		return false;
	}
	const colony::Def* Tools = Bridge->GetDefs() ? Bridge->GetDefs()->find("Rules", "WorkTools") : nullptr;
	const std::string Name = "motionTools." + Motion->tool;
	FaceHold::FThing Small;
	if (FaceHold::Of(Bridge->GetDefs().get(), Row, Small))
	{
		// Smoked, drunk or taken: between the fingers or in the fist, and to the face when the clip brings it there.
		const colony::MotionTrack::Frame& Frame = Actor.GetMotionTrack().now();
		if (!bTake)
		{
			return false;
		}
		const colony::MotionTake& Take = Book.takes[static_cast<size_t>(Frame.take)];
		const TWeakObjectPtr<ASimPawnActor> Mine(const_cast<ASimPawnActor*>(&Actor));
		if (Take.dropped(Frame.time))
		{
			// Let go of: it falls as anything does, turns flat on the way and lies there to be trodden on.
			const FTransform* From = LetGo.Find(Mine);
			if (!From)
			{
				return false;
			}
			TakenOut.FindOrAdd(Mine).Away = EAway::Lies;
			const double Falls = Frame.time - Take.held.to;
			const double Floor = Mesh->GetComponentLocation().Z + 0.5;
			const FVector Start = From->GetLocation();
			const double Down = FMath::Min(490.0 * Falls * Falls, FMath::Max(0.0, Start.Z - Floor));
			const double Share = Start.Z > Floor ? Down / (Start.Z - Floor) : 1.0;
			const FQuat Flat = FRotationMatrix::MakeFromXZ(From->GetUnitAxis(EAxis::X).GetSafeNormal2D(UE_SMALL_NUMBER, Actor.GetActorForwardVector()), FVector::UpVector).ToQuat();
			Fist = FTransform(FQuat::Slerp(From->GetRotation(), Flat, Share), Start + Actor.GetActorForwardVector() * (8.0 * Share) - FVector(0.0, 0.0, Down));
			if (UStaticMesh* End = MotionToolMesh(Row, TipCm, "end"))
			{
				OutMesh = End;
			}
			return true;
		}
		LetGo.Remove(Mine);
		if (FTakenOut* Taken = TakenOut.Find(Mine))
		{
			Taken->Away = Small.bGone && !Take.draws.empty() && Frame.time > Take.draws.back().to ? EAway::Eaten : EAway::Back;
		}
		if (!Take.inHand(Actor.GetMotionTrack().atMain(), Frame.time))
		{
			return false;  // not taken out yet, or put away
		}
		if (Frame.time < Take.litFrom)
		{
			if (UStaticMesh* Fresh = MotionToolMesh(Row, TipCm, "fresh"))
			{
				OutMesh = Fresh;
			}
		}
		if (Small.bGone && !Take.draws.empty() && Frame.time > Take.draws.back().to)
		{
			return false;  // swallowed
		}
		FaceHold::FPlaced Placed;
		if (!FaceHold::Place(Actor, Small, FaceHold::NearOf(Take, Frame.time), Placed))
		{
			return false;
		}
		Fist = Placed.Thing;
		if (Take.drops)
		{
			LetGo.Add(Mine, Fist);
		}
		return true;
	}
	if (!Actor.GetMotionTrack().atMain())
	{
		return false;
	}
	const FVector Forward = Actor.GetActorForwardVector().GetSafeNormal2D();
	const FVector Grip = Fist.GetLocation();
	if (Tools && Tools->text((Name + ".hold").c_str()) == "across")
	{
		// An instrument: strummed at the right hand, its neck to the left one, the strings out from the body.
		const FVector Neck = (Other.GetLocation() - Grip).GetSafeNormal();
		if (Neck.IsNearlyZero())
		{
			return false;
		}
		Fist = FTransform(FRotationMatrix::MakeFromXZ(Neck, Forward + FVector(0.0, 0.0, 0.25)).ToQuat(), Grip);
		return true;
	}
	if (Tools && Tools->text((Name + ".hold").c_str()) == "fist")
	{
		return true;  // a cane or whip: just out of the fist, as BladeFrame has it (docs/design/overseeing.md)
	}
	// A rod, out over the water at a slant; tipped up or down so that the float on its line lies on the water. The model's
	// line hangs straight down when the rod is at `slant`.
	const float Slant = Tools ? static_cast<float>(Tools->number((Name + ".slant").c_str(), 30.0)) : 30.0f;
	const float LineCm = Tools ? static_cast<float>(Tools->number((Name + ".lineM").c_str(), 0.0)) * 100.0f : 0.0f;
	const double WaterZ = Mesh->GetComponentLocation().Z + static_cast<double>(At->seatM) * 100.0;
	float Low = Slant - 18.0f;
	float High = Slant + 18.0f;
	for (int32 Step = 0; Step < 10; ++Step)
	{
		const float Mid = (Low + High) * 0.5f;
		const double FloatZ = Grip.Z + TipCm * FMath::Sin(FMath::DegreesToRadians(Mid)) - LineCm * FMath::Cos(FMath::DegreesToRadians(Mid - Slant));
		(FloatZ < WaterZ ? Low : High) = Mid;
	}
	const float Pitch = FMath::DegreesToRadians((Low + High) * 0.5f);
	const FVector Along = Forward * FMath::Cos(Pitch) + FVector(0.0, 0.0, FMath::Sin(Pitch));
	Fist = FTransform(FRotationMatrix::MakeFromXZ(Along, FVector::UpVector).ToQuat(), Grip);
	return true;
}

void UWorkToolSubsystem::PutAway(const TWeakObjectPtr<ASimPawnActor>& Actor, const TWeakObjectPtr<UStaticMeshComponent>& Held, const FTakenOut* Taken)
{
	if (!Held.IsValid())
	{
		return;
	}
	UCarriedThingsSubsystem* Carried = UCarriedThingsSubsystem::Get(GetWorld());
	const EAway Away = Taken ? Taken->Away : EAway::Back;
	if (Carried && Actor.IsValid() && Held->IsVisible() && Away != EAway::Eaten)
	{
		Carried->LetGo(*Actor, Held->GetStaticMesh(), Held->GetComponentTransform(), Taken && Taken->bLong, Away == EAway::Lies);
	}
	Held->DestroyComponent();
}

void UWorkToolSubsystem::ShowInHand(TMap<TWeakObjectPtr<ASimPawnActor>, TWeakObjectPtr<UStaticMeshComponent>>& Things, ASimPawnActor& Actor, USkeletalMeshComponent& Mesh,
	const TCHAR* Bone, UStaticMesh* Shape, const FTransform& World)
{
	TWeakObjectPtr<UStaticMeshComponent>& Slot = Things.FindOrAdd(&Actor);
	if (!Slot.IsValid())
	{
		UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(&Actor);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCastShadow(true);
		Component->RegisterComponent();
		Component->AttachToComponent(&Mesh, FAttachmentTransformRules::KeepWorldTransform, FName(Bone));
		Slot = Component;
	}
	if (Slot->GetStaticMesh() != Shape)
	{
		Slot->SetStaticMesh(Shape);
	}
	FTakenOut& Taken = OthersOut.FindOrAdd(&Actor);
	Slot->SetWorldTransform(UCarriedThingsSubsystem::TakeOut(Actor, World, Taken.Since, false));
	Taken.Since += StepSeconds;
	Slot->SetVisibility(true);
}

void UWorkToolSubsystem::HoldOther(ASimPawnActor& Actor, const colony::ThingView& View, USkeletalMeshComponent& Mesh)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const colony::MotionTrack::Frame& Frame = Actor.GetMotionTrack().now();
	if (!Bridge || !Pawns || Frame.take < 0 || static_cast<size_t>(Frame.take) >= Pawns->GetMotionBook().takes.size())
	{
		return;
	}
	const colony::MotionTake& Take = Pawns->GetMotionBook().takes[static_cast<size_t>(Frame.take)];
	FaceHold::FOther Other;
	if (Take.other.empty() || !FaceHold::PlaceOther(Actor, Bridge->GetDefs().get(), Take, Frame.time, static_cast<uint32>(entt::to_integral(View.id)), FaceHold::FThing(), FaceHold::FPlaced(), Other))
	{
		return;
	}
	float TipCm = 0.0f;
	if (UStaticMesh* Shape = MotionToolMesh(Other.Row, TipCm))
	{
		ShowInHand(Others, Actor, Mesh, TEXT("hand_l"), Shape, Other.Placed.Thing);
		WithOther.Add(&Actor);
	}
}

const colony::WorkMotion* UWorkToolSubsystem::MotionFor(const colony::ThingView& View, EWork Work, UAnimSequence*& Clip)
{
	Clip = nullptr;
	const USimSubsystem* Bridge = BridgeSource.Get();
	USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Bridge || !Pawns || GWorkMocap.GetValueOnGameThread() == 0 || View.motion < 0 || View.welding || Work == EWork::HandTool)
	{
		return nullptr;
	}
	const std::vector<colony::MotionView>& Motions = Bridge->GetCurrentSnapshot().motions;
	if (static_cast<size_t>(View.motion) >= Motions.size())
	{
		return nullptr;
	}
	if ((Work == EWork::Fell || Work == EWork::Mine) && static_cast<colony::WorkToolKind>(View.workTool) == colony::WorkToolKind::Hands)
	{
		return nullptr;  // fists on a tree, a stone in one hand on rock: not a swing with both hands on a handle
	}
	const colony::WorkMotion* Motion = Pawns->GetMotionBook().find(Motions[static_cast<size_t>(View.motion)].def);
	if (!Motion || !Motion->work)
	{
		return nullptr;
	}
	float TipCm = 0.0f;
	if (Work == EWork::Sweep && !MotionToolMesh(Motion->tool, TipCm))
	{
		return nullptr;  // no broom on this machine: nobody sweeps with empty hands
	}
	Clip = Pawns->GetMotionClip(Motion->main);
	return Clip ? Motion : nullptr;
}

UAnimSequence* UWorkToolSubsystem::ClipFor(const colony::ThingView& View, EWork Work, float& Rate)
{
	const bool bHands = static_cast<colony::WorkToolKind>(View.workTool) == colony::WorkToolKind::Hands;
	switch (Work)
	{
		case EWork::Fell:
			Rate = GWorkChopRate.GetValueOnGameThread();
			if (bHands)
			{
				// Punching the trunk: a jab or a cross, by pawn so a crowd doesn't punch in step.
				return LoadClip(WorkMixamoPath(TEXT("Fighting"), (static_cast<uint32>(View.id) & 1u) ? TEXT("CrossPunch") : TEXT("LeadJab")));
			}
			return GWorkChopClip.GetValueOnGameThread() == 1
				? LoadClip(WorkMixamoPath(TEXT("MeleeAxe"), TEXT("ProMeleeAxeStandingMeleeAttackHorizontal")))
				: LoadClip(WorkChopAxePath);
		case EWork::Mine:
			// Overhead blows at the face: the pick, the weapon or the stone.
			Rate = GWorkMineRate.GetValueOnGameThread();
			return LoadClip(WorkMixamoPath(TEXT("MeleeAxe"), TEXT("ProMeleeAxeStandingMeleeAttackDownward")));
		case EWork::BuildHigh:
			Rate = GWorkBuildRate.GetValueOnGameThread();
			return LoadClip(WorkMixamoPath(TEXT("MeleeAxe"), TEXT("ProMeleeAxeStandingMeleeAttackDownward")));
		case EWork::BuildLow:
			Rate = GWorkBuildRate.GetValueOnGameThread();
			// Welding low: kneeling with the hands at the work, the torch held steady.
			return GWorkBuildLowClip.GetValueOnGameThread() == 1 || View.welding ? LoadClip(WorkMixamoPath(TEXT("Farming"), TEXT("FarmingDigAndPlantSeeds")))
																 : LoadClip(WorkMixamoPath(TEXT("Fighting"), TEXT("OneHandHackLow")));
		case EWork::Dig:
			Rate = GWorkBuildRate.GetValueOnGameThread();
			return LoadClip(WorkMixamoPath(TEXT("Farming"), TEXT("FarmingPlantTree")));
		default:
			return nullptr;
	}
}

void UWorkToolSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("work tool");
	USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	TSet<TWeakObjectPtr<ASimPawnActor>> Working;
	TSet<TWeakObjectPtr<ASimPawnActor>> WithTool;
	TSet<TWeakObjectPtr<ASimPawnActor>> Welding;
	WithOther.Reset();
	const double Now = GetWorld()->GetRealTimeSeconds();
	StepSeconds = Bridge ? static_cast<double>(DeltaTime) * FMath::Max(0, Bridge->GetSpeed()) : 0.0;
	if (Bridge && Bridge->GetSim() && Pawns && GWorkTools.GetValueOnGameThread() != 0)
	{
		for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
		{
			const EWork Work = WorkOf(View);
			if (Work == EWork::None)
			{
				continue;
			}
			ASimPawnActor* Actor = Pawns->FindPawn(View.id);
			if (!Actor || Actor->IsRagdoll())
			{
				continue;
			}
			Working.Add(Actor);
			KickUpDust(*Actor, Work, View.welding, Now);
			// The work clip on a loop (a new one blends over the last: crouched to standing as a wall passes half).
			float Rate = 1.0f;
			UAnimSequence* Mocap = nullptr;
			const colony::WorkMotion* Motion = MotionFor(View, Work, Mocap);
			UAnimSequence* Clip = Mocap ? Mocap : ClipFor(View, Work, Rate);
			if (Motion)
			{
				Rate = Motion->rate;
			}
			if (Clip)
			{
				if (!Actor->HasWorkLoop())
				{
					++ChopsStarted;
				}
				Actor->SetWorkLoop(Clip, FMath::Max(0.1f, Rate));
			}
			// The tool in the right fist, the handle out of it the way a blade is held.
			bool bFlip = false;
			UStaticMesh* ToolShape = Work == EWork::Held ? nullptr : ToolMesh(View, Work, bFlip);
			float TipCm = 0.0f;
			if (Motion && !Motion->tool.empty())
			{
				UStaticMesh* Own = MotionToolMesh(Motion->tool, TipCm);
				ToolShape = ToolShape && Work != EWork::Sweep ? ToolShape : Own;
			}
			USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(*Actor);
			FTransform Fist;
			if (Work == EWork::Held)
			{
				if (Mesh)
				{
					HoldOther(*Actor, View, *Mesh);
				}
				if (!Mesh || !PlaceHeld(*Actor, View, ToolShape, Fist))
				{
					continue;
				}
			}
			else if (!ToolShape || !Mesh || !HoldDraw::BladeFrame(Mesh, true, Fist))
			{
				continue;
			}
			if (Motion && Motion->twoHands != 0)
			{
				WorkAlongBothFists(Mesh, Motion->twoHands == 2, Fist);
			}
			const bool bBroom = Work == EWork::Sweep || (Work == EWork::Held && Motion && Motion->tool == "Broom");
			if (bBroom && TipCm > 0.0f)
			{
				// The broom's head on the floor, a few degrees off the fists' line at most.
				const FVector Axis = Fist.GetUnitAxis(EAxis::X);
				float X = static_cast<float>(Axis.X);
				float Y = static_cast<float>(Axis.Y);
				float Z = static_cast<float>(Axis.Z);
				colony::tipToolToFloor(X, Y, Z, static_cast<float>(Fist.GetLocation().Z - Actor->GetActorLocation().Z) - 3.0f, TipCm, 14.0f);
				Fist.SetRotation(FRotationMatrix::MakeFromXZ(FVector(X, Y, Z), Actor->GetActorForwardVector()).ToQuat());
			}
			WithTool.Add(Actor);
			TWeakObjectPtr<UStaticMeshComponent>& Slot = Axes.FindOrAdd(Actor);
			if (!Slot.IsValid())
			{
				UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(Actor);
				Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Component->SetCastShadow(true);
				Component->RegisterComponent();
				Component->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, FName(TEXT("hand_r")));
				Slot = Component;
				++AxesShown;
			}
			if (Slot->GetStaticMesh() != ToolShape)
			{
				Slot->SetStaticMesh(ToolShape);
			}
			const FRotator Turn = Work == EWork::Held ? FRotator::ZeroRotator
				: FRotator(GWorkAxePitch.GetValueOnGameThread(), GWorkAxeYaw.GetValueOnGameThread(),
					GWorkAxeRoll.GetValueOnGameThread() + (bFlip ? 180.0f : 0.0f));
			FTransform World = FTransform(Turn) * FTransform(Fist.GetRotation(), Fist.GetLocation());
			World.SetScale3D(FVector::OneVector);
			FTakenOut& Taken = TakenOut.FindOrAdd(Actor);
			Taken.bLong = ToolShape->GetBoundingBox().GetExtent().GetMax() > 35.0;
			World = UCarriedThingsSubsystem::TakeOut(*Actor, World, Taken.Since, Taken.bLong);
			Taken.Since += StepSeconds;
			Slot->SetWorldTransform(World);
			Slot->SetVisibility(true);
			if (View.welding)
			{
				Welding.Add(Actor);
				UpdateWelder(*Actor, Welders.FindOrAdd(Actor), Slot.Get(), Now);
			}
		}
	}
	for (auto It = Others.CreateIterator(); It; ++It)
	{
		if (!WithOther.Contains(It->Key))
		{
			PutAway(It->Key, It->Value, nullptr);
			OthersOut.Remove(It->Key);
			It.RemoveCurrent();
		}
	}
	for (auto It = LetGo.CreateIterator(); It; ++It)
	{
		if (!WithTool.Contains(It->Key))
		{
			It.RemoveCurrent();
		}
	}
	// Done (or gone, or bare-handed now): the tool goes.
	for (auto It = Axes.CreateIterator(); It; ++It)
	{
		if (WithTool.Contains(It->Key))
		{
			continue;
		}
		PutAway(It->Key, It->Value, TakenOut.Find(It->Key));
		TakenOut.Remove(It->Key);
		It.RemoveCurrent();
	}
	// Welding over (or gone): the mask comes off, the headgear shows again, the torch light goes out.
	for (auto It = Welders.CreateIterator(); It; ++It)
	{
		if (!Welding.Contains(It->Key))
		{
			EndWelder(It->Value);
			It.RemoveCurrent();
		}
	}
	for (auto It = NextDust.CreateIterator(); It; ++It)
	{
		if (!Working.Contains(It->Key))
		{
			It.RemoveCurrent();
		}
	}
	// Work over: the clip blends out.
	for (const TWeakObjectPtr<ASimPawnActor>& Looping : Looped)
	{
		if (Looping.IsValid() && !Working.Contains(Looping))
		{
			Looping->StopWorkLoop();
		}
	}
	Looped = Working;
}

UStaticMesh* UWorkToolSubsystem::MaskMesh()
{
	const FString Key(TEXT("weldingMask"));
	if (const TObjectPtr<UStaticMesh>* Found = Meshes.Find(Key))
	{
		return *Found;
	}
	if (MeshesTried.Contains(Key))
	{
		return nullptr;
	}
	MeshesTried.Add(Key);
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
	const colony::Def* Tools = Defs ? Defs->find("Rules", "WorkTools") : nullptr;
	const std::string Path = Tools ? Tools->text("weldingMask.mesh") : std::string();
	UStaticMesh* Mesh = Path.empty() ? nullptr : LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Path.c_str()));
	if (!Mesh)
	{
		UE_LOG(LogWorkTools, Warning, TEXT("No welding mask model (art step codex-art imports SM_WeldingMask): welders go bare-faced"));
		return nullptr;
	}
	Meshes.Add(Key, Mesh);
	return Mesh;
}

void UWorkToolSubsystem::UpdateWelder(ASimPawnActor& Actor, FWeldKit& Kit, const UStaticMeshComponent* Torch, double Now)
{
	USkeletalMeshComponent* Body = HoldDraw::VisibleMesh(Actor);
	// The mask over the head, placed from the head bone's rest pose like a worn hat (ASimPawnActor::MakeHeadProp).
	if (!Kit.Mask.IsValid() && Body && Body->GetSkeletalMeshAsset())
	{
		const FReferenceSkeleton& Ref = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
		const int32 Bone = Ref.FindBoneIndex(TEXT("head"));
		UStaticMesh* Mesh = MaskMesh();
		const USimSubsystem* Bridge = BridgeSource.Get();
		const colony::Def* Tools = Bridge && Bridge->GetDefs() ? Bridge->GetDefs()->find("Rules", "WorkTools") : nullptr;
		if (Mesh && Bone != INDEX_NONE && Tools)
		{
			const FVector At(Tools->numberAt("weldingMask.at", 0, 0.0), Tools->numberAt("weldingMask.at", 1, 0.0), Tools->numberAt("weldingMask.at", 2, 0.0));
			const float Yaw = static_cast<float>(Tools->number("weldingMask.yaw", 90.0));
			const float Scale = static_cast<float>(Tools->number("weldingMask.scale", 1.0));
			const FTransform BoneRest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone);
			const FTransform Place(FRotator(0.0f, Yaw, 0.0f), BoneRest.GetLocation() + At, FVector(Scale));
			UStaticMeshComponent* Mask = NewObject<UStaticMeshComponent>(&Actor);
			Mask->SetStaticMesh(Mesh);
			Mask->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mask->SetCanEverAffectNavigation(false);
			Mask->bReceivesDecals = false;
			Mask->SetupAttachment(Body, TEXT("head"));
			Mask->SetRelativeTransform(Place.GetRelativeTransform(BoneRest));
			Mask->RegisterComponent();
			Kit.Mask = Mask;
			++MasksShown;
		}
	}
	// Whatever is worn on the head is hidden under it (and only hidden: the sim's apparel never changes). Checked every
	// frame, since a change of clothes makes new meshes.
	if (Kit.Mask.IsValid())
	{
		TSet<uint32> HeadItems;
		for (const FSimWornPiece& Piece : Actor.GetApparel().Pieces)
		{
			if (Piece.bHeadwear)
			{
				HeadItems.Add(Piece.Item);
			}
		}
		const TArray<TObjectPtr<UMeshComponent>>& Worn = Actor.GetWornMeshes();
		const TArray<uint32>& Items = Actor.GetWornMeshItems();
		for (int32 i = 0; i < Worn.Num() && i < Items.Num(); ++i)
		{
			UMeshComponent* Piece = Worn[i];
			if (Piece && HeadItems.Contains(Items[i]) && Piece->IsVisible())
			{
				Piece->SetVisibility(false);
				Kit.Hidden.Add(Piece);
			}
		}
	}
	if (!Torch)
	{
		return;
	}
	// The flame at the torch's nozzle: a blue-white light that flickers, and sparks every so often.
	const FVector Flame = Torch->GetComponentTransform().TransformPosition(FVector(22.0, 0.0, 0.0));
	if (!Kit.Light.IsValid())
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(&Actor);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->SetAttenuationRadius(350.0f);
		Light->SetLightColor(FLinearColor(0.65f, 0.8f, 1.0f));
		Light->RegisterComponent();
		Kit.Light = Light;
	}
	Kit.Light->SetWorldLocation(Flame);
	Kit.Light->SetIntensity(FMath::FRandRange(1500.0f, 6000.0f));
	if (Now >= Kit.NextSpark)
	{
		Kit.NextSpark = Now + FMath::FRandRange(0.12, 0.3);
		if (UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
		{
			Blast->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, Flame + FVector(0.0, 0.0, -4.0), FMath::FRandRange(18.0f, 32.0f), 0.35f,
				FLinearColor(1.0f, 0.75f, 0.45f), 1.6f);
		}
	}
}

void UWorkToolSubsystem::EndWelder(FWeldKit& Kit)
{
	if (Kit.Mask.IsValid())
	{
		Kit.Mask->DestroyComponent();
	}
	if (Kit.Light.IsValid())
	{
		Kit.Light->DestroyComponent();
	}
	for (const TWeakObjectPtr<UMeshComponent>& Piece : Kit.Hidden)
	{
		if (Piece.IsValid())
		{
			Piece->SetVisibility(true);
		}
	}
	Kit.Hidden.Reset();
}

void UWorkToolSubsystem::KickUpDust(ASimPawnActor& Actor, EWork Work, bool bWelding, double Now)
{
	// Building, digging and mining throw up dust at the work in front of the pawn every second or so (sneed 2026-12-07).
	if (Work == EWork::Fell || Work == EWork::HandTool || Work == EWork::Held || Work == EWork::Sweep || Work == EWork::None)
	{
		return;
	}
	double& Next = NextDust.FindOrAdd(&Actor, Now + FMath::FRandRange(0.2, 0.9));
	if (Now < Next)
	{
		return;
	}
	Next = Now + FMath::FRandRange(0.8, 1.5);
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const USkeletalMeshComponent* Body = HoldDraw::VisibleMesh(Actor);
	if (!Blast || !Body)
	{
		return;
	}
	const FVector Forward = Actor.GetActorForwardVector().GetSafeNormal2D();
	const FVector Feet = Body->GetComponentLocation();
	const float Up = Work == EWork::BuildHigh || Work == EWork::Mine ? 110.0f : 10.0f;
	const FVector At = Feet + Forward * 65.0f + FVector(0.0, 0.0, Up);
	const EImpactDust Dust = Work == EWork::Dig ? EImpactDust::Soil : (bWelding ? EImpactDust::Metal : EImpactDust::Stone);
	if (Blast->AddSurfaceImpact(At, -Forward, -Forward, bWelding ? 0.2f : 0.35f, Dust))
	{
		++DustKicked;
	}
}
