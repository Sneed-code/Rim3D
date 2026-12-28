// Live 3D fire (docs/design/live-fire.md): Niagara Fluids gas simulations for every fire near enough to see.
#include "LiveFireSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfacePhysicsAsset.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

#include "FrameCost.h"
#include "SimSubsystem.h"
#include "GameFireSubsystem.h"
#include "SkySubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogLiveFire, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GLiveFire(TEXT("Fire.Live"), 1, TEXT("1: fires near enough to see are live 3D gas simulations (Niagara Fluids); 0: the old flames everywhere."));
	TAutoConsoleVariable<float> GLiveNearM(TEXT("Fire.Live.NearM"), 20.0f, TEXT("Metres from the camera a fire runs at full detail (Fire.Live.NearRes)."));
	TAutoConsoleVariable<float> GLiveMidM(TEXT("Fire.Live.MidM"), 60.0f, TEXT("Metres from the camera a fire runs at mid detail (Fire.Live.MidRes)."));
	TAutoConsoleVariable<float> GLiveFarM(TEXT("Fire.Live.FarM"), 300.0f, TEXT("Metres from the camera a fire is live at all (Fire.Live.FarRes); beyond it, the old flames."));
	TAutoConsoleVariable<int32> GLiveNearRes(TEXT("Fire.Live.NearRes"), 128, TEXT("Cells along the longest side of a near fire's simulation."));
	TAutoConsoleVariable<int32> GLiveMidRes(TEXT("Fire.Live.MidRes"), 64, TEXT("Cells along the longest side of a mid-range fire's simulation."));
	TAutoConsoleVariable<int32> GLiveFarRes(TEXT("Fire.Live.FarRes"), 32, TEXT("Cells along the longest side of a far fire's simulation."));
	TAutoConsoleVariable<int32> GLiveMaxSims(TEXT("Fire.Live.MaxSims"), 48, TEXT("Live fire simulations at most; the farthest beyond it draw no flames (only their light and embers)."));
	TAutoConsoleVariable<float> GLiveBudgetCells(TEXT("Fire.Live.BudgetCells"), 10.0f, TEXT("Millions of simulation cells at most across every live fire; over it, the farthest drop a tier at a time."));
	TAutoConsoleVariable<float> GLiveBlockM(TEXT("Fire.Live.BlockM"), 3.0f, TEXT("Ground fire is gathered into blocks this many metres across, one simulation each."));
	TAutoConsoleVariable<float> GLiveClaimSeconds(TEXT("Fire.Live.ClaimSeconds"), 0.8f, TEXT("Seconds a new simulation burns before the old flames under it stop (it needs a moment to catch)."));
	TAutoConsoleVariable<float> GLiveTierHold(TEXT("Fire.Live.TierHold"), 1.5f, TEXT("Seconds a fire must want another tier before its simulation is swapped."));
	TAutoConsoleVariable<float> GLiveDieSeconds(TEXT("Fire.Live.DieSeconds"), 4.0f, TEXT("Seconds a simulation whose fire went out keeps burning out before it is removed."));
	TAutoConsoleVariable<float> GLiveScale(TEXT("Fire.Live.Scale"), 1.0f, TEXT("Size of every live fire's simulation, times the fire it shows."));
	TAutoConsoleVariable<float> GLiveHeight(TEXT("Fire.Live.HeightRatio"), 1.8f, TEXT("A ground fire's simulation height over its width (Fire.Live.ScaleMode 0)."));
	TAutoConsoleVariable<float> GLiveLift(TEXT("Fire.Live.Lift"), 0.0f, TEXT("A ground fire's simulation is raised this part of its height (0: the template's origin on the ground)."));
	TAutoConsoleVariable<int32> GLiveScaleMode(TEXT("Fire.Live.ScaleMode"), 1, TEXT("1: the template scaled as a whole to the fire (its own shape kept); 0: its User.WorldSpaceSize set to the fire's box."));
	TAutoConsoleVariable<FString> GLiveGroundMesh(TEXT("Fire.Live.GroundMesh"), TEXT(""), TEXT("A static mesh the ground fire burns from (User.StaticMesh); empty: the template's own."));
	TAutoConsoleVariable<int32> GLiveBodies(TEXT("Fire.Live.Bodies"), 1, TEXT("1: burning bodies are live simulations that follow the body."));
	TAutoConsoleVariable<int32> GLiveBodyCollide(TEXT("Fire.Live.BodyCollide"), 1, TEXT("1: a burning body's physics asset is solid to its fire's gas (flames flow round the limbs)."));
	TAutoConsoleVariable<float> GLiveBodySize(TEXT("Fire.Live.BodySizeM"), 1.5f, TEXT("Width of a burning body's simulation, metres."));
	TAutoConsoleVariable<float> GLiveBodyLift(TEXT("Fire.Live.BodyLift"), 0.0f, TEXT("A burning body's simulation is raised this many cm above the body's origin."));
	TAutoConsoleVariable<int32> GLiveFallback(TEXT("Fire.Live.Fallback"), 0,
		TEXT("1: a fire beyond the live range or budget (or a new one still catching) draws the old flipbook flames; 0 (sneed 2026-12-14, \"no flat cards\"): never, while Fire.Live is on."));
	TAutoConsoleVariable<float> GLiveGain(TEXT("Fire.Live.Gain"), 1.0f,
		TEXT("The fire's emission (the gas material's FireGain) at the exposure Fire.Live.GainRefEV, times the template's own; it follows the camera's exposure from there (docs/design/live-fire.md \"Colour and brightness\")."));
	TAutoConsoleVariable<float> GLiveGainFollow(TEXT("Fire.Live.GainFollow"), 0.85f,
		TEXT("How much of the camera's exposure the fire's brightness follows (1: it looks the same at noon and at night; 0: fixed, physical, white-hot at night)."));
	TAutoConsoleVariable<float> GLiveGainRefEV(TEXT("Fire.Live.GainRefEV"), 9.0f, TEXT("The exposure (EV100) at which the template's own brightness is right (Fire.Live.Gain 1)."));
	TAutoConsoleVariable<int32> GLiveTrees(TEXT("Fire.Live.Trees"), 1, TEXT("1: a burning tree is a live simulation as tall as the tree, its flames rising off the tree's own mesh."));
	TAutoConsoleVariable<float> GLiveTreeRes(TEXT("Fire.Live.TreeResScale"), 1.25f, TEXT("A burning tree's cells along its longest side, times its tier's (it is tall)."));
	TAutoConsoleVariable<int32> GLiveDrawBounds(TEXT("Fire.Live.DrawBounds"), 0, TEXT("1: draw each simulation's box (to tune the range rules)."));
	TAutoConsoleVariable<FString> GLiveGroundTemplate(TEXT("Fire.Live.GroundTemplate"), TEXT("/NiagaraFluids/Templates/Gas/3D/Systems/Grid3D_Gas_Fire.Grid3D_Gas_Fire"),
		TEXT("The template ground fire uses when the LiveFireArt copy (NS_LiveFire_Ground) isn't there."));
	TAutoConsoleVariable<FString> GLiveBodyTemplate(TEXT("Fire.Live.BodyTemplate"), TEXT("/NiagaraFluids/Templates/Gas/3D/Systems/Grid3D_MovingGridFire.Grid3D_MovingGridFire"),
		TEXT("The template a burning body uses when the LiveFireArt copy (NS_LiveFire_Moving) isn't there."));

	FVector LiveFireBaseSize(const UNiagaraSystem& System)
	{
		const FNiagaraParameterStore& Store = System.GetExposedParameters();
		for (const FNiagaraVariableWithOffset& Var : Store.ReadParameterVariables())
		{
			if (!Var.GetName().ToString().EndsWith(TEXT("WorldSpaceSize")) || Var.IsDataInterface() || Var.IsUObject())
			{
				continue;
			}
			const uint8* Data = Store.GetParameterData(Var.Offset);
			if (!Data)
			{
				break;
			}
			if (Var.GetType() == FNiagaraTypeDefinition::GetFloatDef())
			{
				return FVector(FMath::Max(10.0f, *reinterpret_cast<const float*>(Data)));
			}
			if (Var.GetType() == FNiagaraTypeDefinition::GetVec3Def())
			{
				const float* F = reinterpret_cast<const float*>(Data);
				return FVector(FMath::Max(10.0f, F[0]), FMath::Max(10.0f, F[1]), FMath::Max(10.0f, F[2]));
			}
		}
		return FVector(200.0);
	}
}

bool ULiveFireSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId ULiveFireSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULiveFireSubsystem, STATGROUP_Tickables);
}

void ULiveFireSubsystem::Deinitialize()
{
	for (FSim& Sim : Sims)
	{
		if (UNiagaraComponent* Component = Sim.Component.Get())
		{
			Component->DestroyComponent();
		}
	}
	Sims.Reset();
	Super::Deinitialize();
}

bool ULiveFireSubsystem::IsOn() const
{
	return GLiveFire.GetValueOnGameThread() != 0 && (!bSystemsTried || GroundSystem != nullptr);
}

UNiagaraSystem* ULiveFireSubsystem::LoadSystem(const TCHAR* Generated, const FString& Template) const
{
	const FString Path = FString::Printf(TEXT("/Game/Rim3D/Generated/LiveFire/%s.%s"), Generated, Generated);
	if (UNiagaraSystem* Made = LoadObject<UNiagaraSystem>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		return Made;
	}
	return LoadObject<UNiagaraSystem>(nullptr, *Template, nullptr, LOAD_NoWarn | LOAD_Quiet);
}

bool ULiveFireSubsystem::EnsureSystems()
{
	if (!bSystemsTried)
	{
		bSystemsTried = true;
		// -LiveFireCVars=Fire.Live.Gain=0.02,Fire.Live.GainFollow=1: set from the command line for PC test sweeps
		// (-ini:Engine:[SystemSettings] didn't reach these game-module variables, PC test 2026-12-14).
		FString CVarList;
		if (FParse::Value(FCommandLine::Get(), TEXT("LiveFireCVars="), CVarList, false))
		{
			TArray<FString> Pairs;
			CVarList.ParseIntoArray(Pairs, TEXT(","));
			for (const FString& Pair : Pairs)
			{
				FString Name;
				FString Value;
				if (Pair.Split(TEXT("="), &Name, &Value))
				{
					if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*Name))
					{
						Var->Set(*Value, ECVF_SetByCommandline);
						UE_LOG(LogLiveFire, Display, TEXT("Live fire: %s = %s (command line)"), *Name, *Value);
					}
				}
			}
		}
		GroundSystem = LoadSystem(TEXT("NS_LiveFire_Ground"), GLiveGroundTemplate.GetValueOnGameThread());
		BodySystem = LoadSystem(TEXT("NS_LiveFire_Moving"), GLiveBodyTemplate.GetValueOnGameThread());
		if (!GroundSystem)
		{
			UE_LOG(LogLiveFire, Warning, TEXT("No live fire system (is the NiagaraFluids plugin on?): fires keep the old flames"));
		}
		if (GroundSystem)
		{
			GroundBaseSize = LiveFireBaseSize(*GroundSystem);
		}
		if (BodySystem)
		{
			BodyBaseSize = LiveFireBaseSize(*BodySystem);
		}
		UE_LOG(LogLiveFire, Display, TEXT("Live fire: ground %s (domain %s cm), body %s (domain %s cm)"), GroundSystem ? *GroundSystem->GetPathName() : TEXT("none"),
			*GroundBaseSize.ToString(), BodySystem ? *BodySystem->GetPathName() : TEXT("none"), *BodyBaseSize.ToString());
	}
	return GroundSystem != nullptr;
}

uint64 ULiveFireSubsystem::BlockKey(const FVector& At) const
{
	const double Block = FMath::Max(0.5f, GLiveBlockM.GetValueOnGameThread()) * 100.0;
	const int64 X = FMath::FloorToInt64(At.X / Block) + (1LL << 30);
	const int64 Y = FMath::FloorToInt64(At.Y / Block) + (1LL << 30);
	return (static_cast<uint64>(X) << 32) ^ static_cast<uint64>(Y);
}

ULiveFireSubsystem::FSim* ULiveFireSubsystem::FindLive(uint64 Key, bool bBody)
{
	for (FSim& Sim : Sims)
	{
		if (Sim.Key == Key && Sim.bBody == bBody && !Sim.bDying)
		{
			return &Sim;
		}
	}
	return nullptr;
}

bool ULiveFireSubsystem::AddGroundFire(const FVector& Base, float RadiusCm, float Strength)
{
	if (UGameFireSubsystem* Wild = GetWorld()->GetSubsystem<UGameFireSubsystem>(); Wild && Wild->IsOn())
	{
		// Fire on the ground is the wild fire kit's (docs/design/wild-fire.md); bodies, trees and bursts are simulated here.
		Wild->AddPool(Base, RadiusCm, Strength);
		return true;
	}
	if (!IsOn() || !EnsureSystems())
	{
		return false;
	}
	const uint64 Key = BlockKey(Base);
	FBlockWant& Want = BlockWants.FindOrAdd(Key);
	const FVector Reach(FMath::Max(RadiusCm, 15.0f), FMath::Max(RadiusCm, 15.0f), 0.0);
	Want.Box += Base - Reach;
	Want.Box += Base + Reach;
	Want.Strength = FMath::Max(Want.Strength, Strength);
	++Want.Count;
	const float Claim = GLiveClaimSeconds.GetValueOnGameThread();
	for (const FSim& Sim : Sims)
	{
		// A dying simulation still covers its fire for its first moments, while the one replacing it catches.
		if (Sim.Key == Key && !Sim.bBody && Sim.Age >= Claim && (!Sim.bDying || Sim.DyingFor < 1.5f))
		{
			++ClaimsThisFrame;
			return true;
		}
	}
	// No flat flames while live fire is on (sneed 2026-12-14): a fire not live yet shows nothing of its own but its light.
	return GLiveFallback.GetValueOnGameThread() == 0;
}

bool ULiveFireSubsystem::AddTreeFire(uint64 Key, UStaticMesh* Mesh, const FTransform& Tree, float Strength)
{
	if (!Mesh || !IsOn() || GLiveTrees.GetValueOnGameThread() == 0 || !EnsureSystems())
	{
		return false;
	}
	FTreeWant& Want = TreeWants.FindOrAdd(Key | (1ULL << 63));
	Want.Mesh = Mesh;
	Want.Tree = Tree;
	Want.Strength = FMath::Max(Want.Strength, Strength);
	return true;
}

void ULiveFireSubsystem::TrackBrightness(UNiagaraComponent& Component)
{
	Tracked.Add(&Component);
	ApplyBrightness(Component, GetBrightness());
}

float ULiveFireSubsystem::BaseGainOf(const UNiagaraSystem* System)
{
	if (!System)
	{
		return 0.0f;
	}
	if (const float* Known = BaseGains.Find(System))
	{
		return *Known;
	}
	// The template's own FireGain, which the art step copied into User.LiveFireGain's default: the look the template was
	// made with. Fire.Live.Gain scales from it (PC test 2026-12-14: the template's value read white at night and showed
	// nothing at noon, so a fixed number can't be right for both).
	float Base = 0.0f;
	const FNiagaraVariable Var(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.LiveFireGain"));
	const FNiagaraUserRedirectionParameterStore& Store = System->GetExposedParameters();
	if (Store.IndexOf(Var) != INDEX_NONE)
	{
		Base = Store.GetParameterValue<float>(Var);
	}
	UE_LOG(LogLiveFire, Display, TEXT("Live fire: %s FireGain base %.4f"), *System->GetName(), Base);
	BaseGains.Add(System, Base);
	return Base;
}

void ULiveFireSubsystem::ApplyBrightness(UNiagaraComponent& Component, float Multiplier)
{
	const float Base = BaseGainOf(Component.GetAsset());
	if (Base > 0.0f)
	{
		Component.SetVariableFloat(TEXT("LiveFireGain"), Base * Multiplier);
	}
}

float ULiveFireSubsystem::GetBrightness() const
{
	float EV = GLiveGainRefEV.GetValueOnGameThread();
	if (const UWorld* World = GetWorld())
	{
		if (const USkySubsystem* Sky = World->GetSubsystem<USkySubsystem>())
		{
			EV = Sky->GetExposure();
		}
	}
	const float Follow = FMath::Clamp(GLiveGainFollow.GetValueOnGameThread(), 0.0f, 1.5f);
	return FMath::Max(0.0f, GLiveGain.GetValueOnGameThread()) * FMath::Pow(2.0f, Follow * (EV - GLiveGainRefEV.GetValueOnGameThread()));
}

bool ULiveFireSubsystem::AddBodyFire(AActor* Body, USceneComponent* AttachTo, FName Socket, const FVector& Base, bool bLying)
{
	if (!Body || !IsOn() || GLiveBodies.GetValueOnGameThread() == 0 || !EnsureSystems() || !BodySystem)
	{
		return false;
	}
	const uint64 Key = Body->GetUniqueID();
	FBodyWant& Want = BodyWants.FindOrAdd(Key);
	Want.Body = Body;
	Want.AttachTo = AttachTo ? AttachTo : Body->GetRootComponent();
	Want.Socket = AttachTo ? Socket : NAME_None;
	Want.Base = Base;
	Want.bLying = bLying;
	const float Claim = GLiveClaimSeconds.GetValueOnGameThread();
	for (const FSim& Sim : Sims)
	{
		if (Sim.Key == Key && Sim.bBody && Sim.Age >= Claim && (!Sim.bDying || Sim.DyingFor < 1.5f))
		{
			++ClaimsThisFrame;
			return true;
		}
	}
	return GLiveFallback.GetValueOnGameThread() == 0;
}

int32 ULiveFireSubsystem::GetSims() const
{
	int32 Count = 0;
	for (const FSim& Sim : Sims)
	{
		Count += Sim.bDying ? 0 : 1;
	}
	return Count;
}

int32 ULiveFireSubsystem::GetSimsAt(ELiveFireTier Tier) const
{
	int32 Count = 0;
	for (const FSim& Sim : Sims)
	{
		Count += !Sim.bDying && Sim.Tier == Tier ? 1 : 0;
	}
	return Count;
}

int32 ULiveFireSubsystem::GetTreeSims() const
{
	int32 Count = 0;
	for (const FSim& Sim : Sims)
	{
		Count += !Sim.bDying && Sim.bTree ? 1 : 0;
	}
	return Count;
}

int32 ULiveFireSubsystem::GetBodySims() const
{
	int32 Count = 0;
	for (const FSim& Sim : Sims)
	{
		Count += !Sim.bDying && Sim.bBody ? 1 : 0;
	}
	return Count;
}

ELiveFireTier ULiveFireSubsystem::TierFor(float DistanceCm) const
{
	const float M = DistanceCm / 100.0f;
	if (M <= GLiveNearM.GetValueOnGameThread())
	{
		return ELiveFireTier::Near;
	}
	if (M <= GLiveMidM.GetValueOnGameThread())
	{
		return ELiveFireTier::Mid;
	}
	if (M <= GLiveFarM.GetValueOnGameThread())
	{
		return ELiveFireTier::Far;
	}
	return ELiveFireTier::None;
}

int32 ULiveFireSubsystem::ResolutionFor(ELiveFireTier Tier) const
{
	switch (Tier)
	{
	case ELiveFireTier::Near: return FMath::Clamp(GLiveNearRes.GetValueOnGameThread(), 8, 512);
	case ELiveFireTier::Mid: return FMath::Clamp(GLiveMidRes.GetValueOnGameThread(), 8, 512);
	case ELiveFireTier::Far: return FMath::Clamp(GLiveFarRes.GetValueOnGameThread(), 8, 512);
	default: return 0;
	}
}

ELiveFireTier ULiveFireSubsystem::Coarser(ELiveFireTier Tier)
{
	switch (Tier)
	{
	case ELiveFireTier::Near: return ELiveFireTier::Mid;
	case ELiveFireTier::Mid: return ELiveFireTier::Far;
	default: return ELiveFireTier::None;
	}
}

void ULiveFireSubsystem::SetUserParams(UNiagaraComponent& Component, UNiagaraSystem& System, int32 Resolution, const FVector& WorldSize, AActor* Body, UStaticMesh* SourceMesh)
{
	const bool bLog = !bLoggedParams;
	bLoggedParams = true;
	// A tree's simulation is sized in its own (scaled) space; the rest by Fire.Live.ScaleMode.
	const bool bSetSize = GLiveScaleMode.GetValueOnGameThread() == 0 || SourceMesh != nullptr;
	AActor* SunActor = nullptr;
	UDirectionalLightComponent* Sun = nullptr;
	if (const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>())
	{
		Sun = Sky->GetSun();
		SunActor = Sun ? Sun->GetOwner() : nullptr;
	}
	TArray<FNiagaraVariable> Params;
	System.GetExposedParameters().GetUserParameters(Params);
	for (const FNiagaraVariable& Param : Params)
	{
		FString Name = Param.GetName().ToString();
		Name.RemoveFromStart(TEXT("User."));
		const FNiagaraTypeDefinition& Type = Param.GetType();
		if (bLog)
		{
			UE_LOG(LogLiveFire, Display, TEXT("Live fire user parameter of %s: %s (%s)"), *System.GetName(), *Name, *Type.GetName());
		}
		const FName Short(*Name);
		if (Name == TEXT("ResolutionMaxAxis"))
		{
			if (Type == FNiagaraTypeDefinition::GetIntDef())
			{
				Component.SetVariableInt(Short, Resolution);
			}
			else if (Type == FNiagaraTypeDefinition::GetFloatDef())
			{
				Component.SetVariableFloat(Short, static_cast<float>(Resolution));
			}
		}
		else if (Name == TEXT("WorldSpaceSize") && bSetSize && !WorldSize.IsNearlyZero())
		{
			if (Type == FNiagaraTypeDefinition::GetVec3Def())
			{
				Component.SetVariableVec3(Short, WorldSize);
			}
			else if (Type == FNiagaraTypeDefinition::GetFloatDef())
			{
				Component.SetVariableFloat(Short, static_cast<float>(WorldSize.GetMax()));
			}
		}
		else if (Name == TEXT("DrawBounds"))
		{
			const bool bDraw = GLiveDrawBounds.GetValueOnGameThread() != 0;
			if (Type == FNiagaraTypeDefinition::GetBoolDef())
			{
				Component.SetVariableBool(Short, bDraw);
			}
			else if (Type == FNiagaraTypeDefinition::GetIntDef())
			{
				Component.SetVariableInt(Short, bDraw ? 1 : 0);
			}
		}
		else if (Name == TEXT("LiveFireGain") && Type == FNiagaraTypeDefinition::GetFloatDef())
		{
			ApplyBrightness(Component, GetBrightness());
		}
		else if (Name == TEXT("StaticMesh") && SourceMesh)
		{
			// A burning tree: the flames come off its own trunk, branches and crown.
			UNiagaraFunctionLibrary::OverrideSystemUserVariableStaticMesh(&Component, Name, SourceMesh);
		}
		else if (Name == TEXT("StaticMesh") && !Body)
		{
			const FString MeshPath = GLiveGroundMesh.GetValueOnGameThread();
			if (!MeshPath.IsEmpty())
			{
				if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *MeshPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
				{
					UNiagaraFunctionLibrary::OverrideSystemUserVariableStaticMesh(&Component, Name, Mesh);
				}
			}
		}
		else if (Name.StartsWith(TEXT("DirectionalLight")) && Type.IsUObject() && Sun)
		{
			// The sun lights the smoke inside the simulation (the templates bake one or two directional lights).
			const UClass* Wanted = Type.GetClass();
			if (Wanted && Wanted->IsChildOf(AActor::StaticClass()))
			{
				Component.SetVariableActor(Short, SunActor);
			}
			else
			{
				Component.SetVariableObject(Short, Sun);
			}
		}
		else if (Name == TEXT("Collide_PhysicsAsset") && Body && Type.IsDataInterface() && GLiveBodyCollide.GetValueOnGameThread() != 0)
		{
			// The body as a solid in the gas: flames part round the limbs and lick up the back.
			UNiagaraDataInterfacePhysicsAsset* Solid = NewObject<UNiagaraDataInterfacePhysicsAsset>(&Component);
			Solid->SoftSourceActor = Body;
			Component.GetOverrideParameters().SetDataInterface(Solid, Param);
		}
	}
}

UNiagaraComponent* ULiveFireSubsystem::StartSim(UNiagaraSystem* System, const FVector& Location, float Scale, int32 Resolution, AActor* Body, USceneComponent* AttachTo, FName Socket,
	const FVector& WorldSize, const FTransform* Tree, UStaticMesh* TreeMesh)
{
	if (!System)
	{
		return nullptr;
	}
	UNiagaraComponent* Component = nullptr;
	if (AttachTo)
	{
		Component = UNiagaraFunctionLibrary::SpawnSystemAttached(System, AttachTo, Socket, Location, FRotator::ZeroRotator, FVector(Scale),
			EAttachLocation::KeepRelativeOffset, false, ENCPoolMethod::None, false, false);
		if (Component)
		{
			// Upright whatever the body does (the gas rises; a turned grid would make it fall sideways).
			Component->SetUsingAbsoluteRotation(true);
			Component->SetWorldRotation(FRotator::ZeroRotator);
		}
	}
	else if (Tree && TreeMesh)
	{
		// In the tree's own place, turn (about the vertical only: the gas must rise straight up) and size, so the mesh the
		// flames come off lies exactly over the drawn tree; the box is given in that scaled space.
		const float TreeScale = FMath::Max(0.05f, static_cast<float>(Tree->GetScale3D().GetMax()));
		Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System, Tree->GetLocation(), FRotator(0.0, Tree->Rotator().Yaw, 0.0), FVector(TreeScale), false,
			false, ENCPoolMethod::None, false);
		if (Component)
		{
			SetUserParams(*Component, *System, Resolution, WorldSize / TreeScale, nullptr, TreeMesh);
			Component->Activate(true);
		}
		return Component;
	}
	else
	{
		Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System, Location, FRotator::ZeroRotator, FVector(Scale), false, false, ENCPoolMethod::None, false);
	}
	if (!Component)
	{
		return nullptr;
	}
	SetUserParams(*Component, *System, Resolution, WorldSize, Body);
	Component->Activate(true);
	return Component;
}

void ULiveFireSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("live fire");
	Super::Tick(DeltaTime);
	ClaimsLastFrame = ClaimsThisFrame;
	ClaimsThisFrame = 0;
	TMap<uint64, FBlockWant> Blocks = MoveTemp(BlockWants);
	TMap<uint64, FBodyWant> Bodies = MoveTemp(BodyWants);
	TMap<uint64, FTreeWant> Trees = MoveTemp(TreeWants);
	BlockWants.Reset();
	BodyWants.Reset();
	TreeWants.Reset();
	UWorld* World = GetWorld();
	const bool bOn = World && IsOn() && GroundSystem;
	const USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	const bool bPaused = Bridge && Bridge->GetSpeed() <= 0;
	const float Delta = bPaused ? 0.0f : DeltaTime;
	FVector Camera = FVector::ZeroVector;
	if (const APlayerCameraManager* Manager = World ? UGameplayStatics::GetPlayerCameraManager(World, 0) : nullptr)
	{
		Camera = Manager->GetCameraLocation();
	}

	// What each fire would like to be: its tier by distance, then the budget.
	struct FCandidate
	{
		uint64 Key = 0;
		bool bBody = false;
		float Distance = 0.0f;
		ELiveFireTier Tier = ELiveFireTier::None;
		FVector Location = FVector::ZeroVector;
		FVector Size = FVector::ZeroVector;
		TWeakObjectPtr<AActor> Body;
		TWeakObjectPtr<USceneComponent> AttachTo;
		FName Socket;
		bool bTree = false;
		TWeakObjectPtr<UStaticMesh> Mesh;
		FTransform Tree;
	};
	TArray<FCandidate> Candidates;
	if (bOn)
	{
		const float Scale = FMath::Max(0.05f, GLiveScale.GetValueOnGameThread());
		const float HeightRatio = FMath::Max(0.5f, GLiveHeight.GetValueOnGameThread());
		for (const TPair<uint64, FBlockWant>& Pair : Blocks)
		{
			const FBlockWant& Want = Pair.Value;
			if (!Want.Box.IsValid)
			{
				continue;
			}
			FCandidate One;
			One.Key = Pair.Key;
			const FVector Extent = Want.Box.GetSize();
			// At least a metre: a torch's or campfire's simulation scaled smaller hid its flame inside the stones (PC test 2026-12-11).
			const float Width = FMath::Max(FMath::Max(Extent.X, Extent.Y) + 40.0f, 100.0f) * Scale * FMath::Clamp(0.7f + 0.3f * Want.Strength, 0.6f, 1.25f);
			One.Size = FVector(Width, Width, FMath::Clamp(Width * HeightRatio, 120.0f, 900.0f));
			const FVector Centre = Want.Box.GetCenter();
			One.Location = FVector(Centre.X, Centre.Y, Want.Box.Min.Z + One.Size.Z * GLiveLift.GetValueOnGameThread());
			One.Distance = FVector::Dist(Camera, One.Location);
			Candidates.Add(One);
		}
		const float BodyWidth = FMath::Max(0.3f, GLiveBodySize.GetValueOnGameThread()) * 100.0f;
		for (const TPair<uint64, FBodyWant>& Pair : Bodies)
		{
			AActor* Body = Pair.Value.Body.Get();
			if (!Body)
			{
				continue;
			}
			FCandidate One;
			One.Key = Pair.Key;
			One.bBody = true;
			One.Body = Body;
			One.AttachTo = Pair.Value.AttachTo;
			One.Socket = Pair.Value.Socket;
			One.Size = Pair.Value.bLying ? FVector(BodyWidth * 1.5f, BodyWidth * 1.5f, BodyWidth) : FVector(BodyWidth, BodyWidth, BodyWidth * 1.6f);
			One.Location = Pair.Value.Base;
			// Bodies come first: a burning person is what the eye goes to.
			One.Distance = FVector::Dist(Camera, One.Location) * 0.5f;
			Candidates.Add(One);
		}
		for (const TPair<uint64, FTreeWant>& Pair : Trees)
		{
			UStaticMesh* Mesh = Pair.Value.Mesh.Get();
			if (!Mesh)
			{
				continue;
			}
			// The whole tree, with room round its crown for the flames to lick out and above it for them to rise.
			const FBox Bounds = Mesh->GetBoundingBox();
			const FVector TreeScale = Pair.Value.Tree.GetScale3D().GetAbs();
			const FVector Extent = Bounds.GetSize() * TreeScale;
			FCandidate One;
			One.Key = Pair.Key;
			One.bTree = true;
			One.Mesh = Mesh;
			One.Tree = Pair.Value.Tree;
			const double Width = FMath::Max(FMath::Max(Extent.X, Extent.Y) * 1.3 + 100.0, 250.0);
			One.Size = FVector(Width, Width, FMath::Clamp(Extent.Z * 1.6 + 150.0, 300.0, 3500.0));
			One.Location = Pair.Value.Tree.GetLocation();
			// Trees come before ground fire: a burning tree is a big thing to see.
			One.Distance = FVector::Dist(Camera, One.Location + FVector(0.0, 0.0, Extent.Z * 0.5)) * 0.7f;
			Candidates.Add(One);
		}
		Candidates.Sort([](const FCandidate& A, const FCandidate& B) { return A.Distance < B.Distance; });
		const int32 MaxSims = FMath::Max(0, GLiveMaxSims.GetValueOnGameThread());
		for (int32 I = 0; I < Candidates.Num(); ++I)
		{
			Candidates[I].Tier = I < MaxSims ? TierFor(Candidates[I].Distance) : ELiveFireTier::None;
		}
		const float TreeRes = FMath::Clamp(GLiveTreeRes.GetValueOnGameThread(), 0.5f, 3.0f);
		const auto Cells = [this, TreeRes](const FCandidate& One)
		{
			const double Res = ResolutionFor(One.Tier) * (One.bTree ? TreeRes : 1.0f);
			const double Longest = FMath::Max(1.0, One.Size.GetMax());
			return Res * Res * Res * (One.Size.X / Longest) * (One.Size.Y / Longest) * (One.Size.Z / Longest);
		};
		const double Budget = FMath::Max(0.1f, GLiveBudgetCells.GetValueOnGameThread()) * 1.0e6;
		double Total = 0.0;
		for (const FCandidate& One : Candidates)
		{
			Total += Cells(One);
		}
		// Simulations still burning out (a swapped tier, a fire gone out) cost their cells until they are removed, so
		// they count too (PC test 2026-12-14: 13.2 M cells in use against a 10 M budget in a spreading blaze).
		for (const FSim& Sim : Sims)
		{
			if (Sim.bDying && Sim.Component.IsValid())
			{
				const FVector Had = Sim.Domain.GetSize();
				const double Longest = FMath::Max(1.0, Had.GetMax());
				const double Res = Sim.Resolution;
				Total += Res * Res * Res * (Had.X / Longest) * (Had.Y / Longest) * (Had.Z / Longest);
			}
		}
		// Over budget: the farthest drop a tier, round after round, until it fits.
		for (int32 Round = 0; Round < 8 && Total > Budget; ++Round)
		{
			for (int32 I = Candidates.Num() - 1; I >= 0 && Total > Budget; --I)
			{
				if (Candidates[I].Tier == ELiveFireTier::None)
				{
					continue;
				}
				Total -= Cells(Candidates[I]);
				Candidates[I].Tier = Coarser(Candidates[I].Tier);
				Total += Cells(Candidates[I]);
			}
		}
	}

	// Simulations to start, keep, swap or let burn out.
	for (FSim& Sim : Sims)
	{
		Sim.bWantedThisTick = false;
	}
	const float Hold = FMath::Max(0.0f, GLiveTierHold.GetValueOnGameThread());
	// What really runs, burning-out simulations included. The plan above can be under the budget while the simulations it
	// wants coarser still hold their old tier (Fire.Live.TierHold), so a spreading blaze ran 13.2 M cells against 10 M
	// (PC test 2026-12-18). Over the budget those drop at once, and nothing new starts past it.
	const double CellBudget = FMath::Max(0.1f, GLiveBudgetCells.GetValueOnGameThread()) * 1.0e6;
	const float TreeResScale = FMath::Clamp(GLiveTreeRes.GetValueOnGameThread(), 0.5f, 3.0f);
	const auto BoxCells = [](double Res, const FVector& Size)
	{
		const double Longest = FMath::Max(1.0, Size.GetMax());
		return Res * Res * Res * (Size.X / Longest) * (Size.Y / Longest) * (Size.Z / Longest);
	};
	double Running = 0.0;
	for (const FSim& Sim : Sims)
	{
		Running += Sim.Component.IsValid() ? BoxCells(Sim.Resolution, Sim.Domain.GetSize()) : 0.0;
	}
	for (FCandidate& One : Candidates)
	{
		if (One.Tier == ELiveFireTier::None)
		{
			continue;
		}
		FSim* Live = FindLive(One.Key, One.bBody);
		bool bStart = Live == nullptr;
		if (Live)
		{
			Live->bWantedThisTick = true;
			const FVector Had = Live->Domain.GetSize();
			// A ground fire that spread well past its box (or burnt down to a fraction of it) gets a new one at once.
			// (Restarts cost a fresh simulation while the old one burns out, so only for a real change: PC test 2026-12-11
			// had half its simulations burning out in a spreading blaze.)
			const bool bOutgrown = !One.bBody && !One.bTree && (One.Size.X > Had.X * 1.6 || One.Size.X < Had.X * 0.35);
			Live->TierChangeFor = One.Tier != Live->Tier ? Live->TierChangeFor + DeltaTime : 0.0f;
			const double NewCells = BoxCells(ResolutionFor(One.Tier) * (One.bTree ? TreeResScale : 1.0f), One.Size);
			const bool bCheaper = NewCells < BoxCells(Live->Resolution, Had);
			const bool bMustDrop = bCheaper && One.Tier != Live->Tier && Running > CellBudget;
			const bool bFits = bCheaper || Running + NewCells <= CellBudget;
			if (bMustDrop || (bFits && (bOutgrown || Live->TierChangeFor > Hold)))
			{
				Live->bDying = true;
				if (UNiagaraComponent* Component = Live->Component.Get())
				{
					Component->Deactivate();
				}
				bStart = true;
			}
		}
		if (!bStart)
		{
			continue;
		}
		if (!Live)
		{
			// A new fire starts as fine as the budget has room for; with no room at all it waits for one burning out.
			while (One.Tier != ELiveFireTier::None && Running + BoxCells(ResolutionFor(One.Tier) * (One.bTree ? TreeResScale : 1.0f), One.Size) > CellBudget)
			{
				One.Tier = Coarser(One.Tier);
			}
			if (One.Tier == ELiveFireTier::None)
			{
				continue;
			}
		}
		AActor* Body = One.Body.Get();
		UNiagaraSystem* System = One.bBody ? BodySystem.Get() : GroundSystem.Get();
		const FVector Base = One.bBody ? BodyBaseSize : GroundBaseSize;
		const float Scale = GLiveScaleMode.GetValueOnGameThread() != 0 ? static_cast<float>(One.Size.GetMax() / FMath::Max(1.0, Base.GetMax())) : 1.0f;
		const FVector Where = One.bBody ? FVector(0.0, 0.0, GLiveBodyLift.GetValueOnGameThread()) : One.Location;
		const int32 Resolution = FMath::RoundToInt32(ResolutionFor(One.Tier) * (One.bTree ? FMath::Clamp(GLiveTreeRes.GetValueOnGameThread(), 0.5f, 3.0f) : 1.0f));
		USceneComponent* AttachTo = One.bBody ? One.AttachTo.Get() : nullptr;
		if ((One.bBody && (!Body || !AttachTo)) || (One.bTree && !One.Mesh.IsValid()))
		{
			continue;
		}
		UNiagaraComponent* Component = StartSim(System, Where, Scale, Resolution, One.bBody ? Body : nullptr, AttachTo, One.Socket, One.Size, One.bTree ? &One.Tree : nullptr,
			One.bTree ? One.Mesh.Get() : nullptr);
		if (!Component)
		{
			continue;
		}
		Running += BoxCells(Resolution, One.Size);
		FSim& Made = Sims.AddDefaulted_GetRef();
		Made.Component = Component;
		Made.Key = One.Key;
		Made.bBody = One.bBody;
		Made.bTree = One.bTree;
		Made.Tier = One.Tier;
		Made.Resolution = Resolution;
		Made.Domain = FBox::BuildAABB(One.Location, One.Size * 0.5);
		Made.bWantedThisTick = true;
	}

	// The brightness follows the camera's exposure (sneed 2026-12-14: at noon the fire burned out to flat white).
	const float Brightness = GetBrightness();
	for (int32 I = Tracked.Num() - 1; I >= 0; --I)
	{
		if (UNiagaraComponent* Component = Tracked[I].Get())
		{
			ApplyBrightness(*Component, Brightness);
		}
		else
		{
			Tracked.RemoveAtSwap(I);
		}
	}

	CellsInUse = 0;
	const float DieSeconds = FMath::Max(0.5f, GLiveDieSeconds.GetValueOnGameThread());
	for (int32 I = Sims.Num() - 1; I >= 0; --I)
	{
		FSim& Sim = Sims[I];
		UNiagaraComponent* Component = Sim.Component.Get();
		if (!Component)
		{
			Sims.RemoveAtSwap(I);
			continue;
		}
		if (!Sim.bDying && !Sim.bWantedThisTick)
		{
			// Its fire went out (or left the range): no more fuel; what is burning rises away and fades.
			Sim.bDying = true;
			Component->Deactivate();
		}
		Component->SetPaused(bPaused);
		ApplyBrightness(*Component, Brightness);
		Sim.Age += Delta;
		if (Sim.bDying)
		{
			Sim.DyingFor += Delta;
			if (Sim.DyingFor > DieSeconds || !bOn)
			{
				Component->DestroyComponent();
				Sims.RemoveAtSwap(I);
				continue;
			}
		}
		else
		{
			const double Longest = FMath::Max(1.0, Sim.Domain.GetSize().GetMax());
			const FVector Size = Sim.Domain.GetSize();
			CellsInUse += static_cast<int64>(FMath::Cube(static_cast<double>(Sim.Resolution)) * (Size.X / Longest) * (Size.Y / Longest) * (Size.Z / Longest));
		}
	}
}
