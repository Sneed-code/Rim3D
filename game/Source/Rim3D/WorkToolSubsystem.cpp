#include "WorkToolSubsystem.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/WorkTools.h"

#include "HoldDraw.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "VisualMesh.h"
#include "WeaponDrawSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorkTools, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GWorkTools(TEXT("Work.Tools"), 1,
		TEXT("1 draws the tool and plays the work clip while a pawn fells, mines, builds or digs; 0 off."));
	TAutoConsoleVariable<int32> GWorkChopClip(TEXT("Work.ChopClip"), 0,
		TEXT("Which chopping clip: 0 the two-handed mocap chop (A_ChopAxe), 1 Mixamo's horizontal axe swing."));
	TAutoConsoleVariable<int32> GWorkBuildLowClip(TEXT("Work.BuildLowClip"), 0,
		TEXT("Low building: 0 the low one-handed blow (hammering at the ground), 1 kneeling with the hands at work."));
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
	if (View.felling)
	{
		return EWork::Fell;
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
		case JobType::WindowWork: return EWork::BuildHigh;
		case JobType::RepairBuilding: return EWork::BuildLow;
		case JobType::RemoveFloor: return EWork::BuildLow;
		case JobType::Earthworks: return EWork::Dig;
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
		case EWork::None:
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
			return GWorkBuildLowClip.GetValueOnGameThread() == 1 ? LoadClip(WorkMixamoPath(TEXT("Farming"), TEXT("FarmingDigAndPlantSeeds")))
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
	USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	TSet<TWeakObjectPtr<ASimPawnActor>> Working;
	TSet<TWeakObjectPtr<ASimPawnActor>> WithTool;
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
			// The work clip on a loop (a new one blends over the last: crouched to standing as a wall passes half).
			float Rate = 1.0f;
			if (UAnimSequence* Clip = ClipFor(View, Work, Rate))
			{
				if (!Actor->HasWorkLoop())
				{
					++ChopsStarted;
				}
				Actor->SetWorkLoop(Clip, FMath::Max(0.1f, Rate));
			}
			// The tool in the right fist, the handle out of it the way a blade is held.
			bool bFlip = false;
			UStaticMesh* ToolShape = ToolMesh(View, Work, bFlip);
			USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(*Actor);
			FTransform Fist;
			if (!ToolShape || !Mesh || !HoldDraw::BladeFrame(Mesh, true, Fist))
			{
				continue;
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
			const FRotator Turn(GWorkAxePitch.GetValueOnGameThread(), GWorkAxeYaw.GetValueOnGameThread(),
				GWorkAxeRoll.GetValueOnGameThread() + (bFlip ? 180.0f : 0.0f));
			FTransform World = FTransform(Turn) * FTransform(Fist.GetRotation(), Fist.GetLocation());
			World.SetScale3D(FVector::OneVector);
			Slot->SetWorldTransform(World);
			Slot->SetVisibility(true);
		}
	}
	// Done (or gone, or bare-handed now): the tool goes.
	for (auto It = Axes.CreateIterator(); It; ++It)
	{
		if (WithTool.Contains(It->Key))
		{
			continue;
		}
		if (It->Value.IsValid())
		{
			It->Value->DestroyComponent();
		}
		It.RemoveCurrent();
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
