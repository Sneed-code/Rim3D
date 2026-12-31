#include "FightSubsystem.h"
#include "ExecutionSubsystem.h"

#include "FrameCost.h"
#include "GameClock.h"
#include "HandsOnSubsystem.h"

#include "LovinHearts.h"

#include "AbilitySubsystem.h"
#include "AnimalActor.h"
#include "AnimalSubsystem.h"

#include "ColonySim/BodyMass.h"
#include "ColonySim/StrikeDrive.h"
#include "ColonySim/Parkour.h"

#include "GoreGibActor.h"
#include "GoreOrgans.h"
#include "ColonySim/Sound.h"
#include "SoundSubsystem.h"
#include "ShooterFeelSubsystem.h"

#include "BlastFxSubsystem.h"
#include "GunFlashSubsystem.h"
#include "SeveredPieceActor.h"

#include "BloodSubsystem.h"
#include "BuildingSubsystem.h"
#include "ClothSubsystem.h"
#include "FieldBubbleSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "GunRangeSubsystem.h"
#include "HoldDraw.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "KeyBindings.h"
#include "LooseSubsystem.h"
#include "OrdersSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "RideDraw.h"
#include "RobotSubsystem.h"
#include "SimSubsystem.h"
#include "SlowTime.h"
#include "SpellGuideSubsystem.h"
#include "StarshipSubsystem.h"
#include "VisualMesh.h"
#include "WeaponDrawSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Health.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Defs.h"
#include "ColonySim/GunFlash.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <algorithm>
#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogFights, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GFightEffects(
		TEXT("Fight.Effects"), 1, TEXT("1 draws tracers, muzzle flashes, impacts, wounds and ragdolls for the sim's fights, 0 draws none."), ECVF_Default);
	TAutoConsoleVariable<int32> GFightHitboxes(
		TEXT("Fight.Hitboxes"), 0, TEXT("1 draws every pawn's hitboxes where the sim has them (colour by body part)."), ECVF_Default);
	TAutoConsoleVariable<int32> GFightDamageNumbers(
		TEXT("Fight.DamageNumbers"), 1, TEXT("1 floats the damage of your own hits over where they landed (playing as a pawn), 0 hides them."), ECVF_Default);
	constexpr float FightDamageNumberSeconds = 1.0f;
	constexpr float FightAlertFlashSeconds = 2.5f;  // how long the "!" stays over a newly alerted enemy

	const TCHAR* const FightSolidMaterialPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");
	const TCHAR* const FightDecalMaterialPath = TEXT("/Game/Rim3D/Generated/Fights/M_WoundDecal.M_WoundDecal");

	// How far the crosshair reaches, metres.
	constexpr float FightAimRangeM = 150.0f;
	/** How fast a loosed arrow's drawn line settles onto the sim's flight (per second). */
	constexpr float FightArrowSettleRate = 14.0f;
	// How far the drawn body may move on between the trigger and the bullet's arrival before a hit on it counts as off
	// the body in the hit check (docs/design/aiming.md "Shots go where the crosshair is").
	constexpr double FightDrawnDriftCm = 5.0;
	// A gun lying this close (metres) is picked up by E.
	constexpr float FightEquipRangeM = 8.0f;
	// Bullets that never report a hit are dropped after this long (real seconds) or this far (cm).
	constexpr float FightTracerMaxAge = 6.0f;
	// A bullet's streak is drawn as long as it flies in this much game time (sneed 2026-12-07: "bring back the bullets that we
	// can see, like hot lead"): at 210 m/s a 1.4 m model is gone between frames, a 6 m streak reads as a tracer. Never shorter
	// than its model, never longer than FightTracerStreakMaxCm, and never back past the muzzle.
	constexpr float FightTracerStreakSeconds = 0.03f;
	constexpr float FightTracerStreakMaxCm = 1200.0f;
	/** A bullet's streak stays on screen at least this long (game seconds), the last part ending on the hit, so a shot at a
	 *  few metres is seen (sneed 2026-12-10). */
	constexpr float FightTracerMinShowSeconds = 0.09f;
	/** ...and is at least this long (cm), up to the whole way from the muzzle. */
	constexpr float FightTracerMinStreakCm = 160.0f;
	const TCHAR* const FightLaserGlowPath = TEXT("/Game/Rim3D/Generated/Guns/M_GunGlow.M_GunGlow");
	constexpr float FightLaserSheathGlow = 1.6f;
	constexpr float FightLaserCoreGlow = 3.0f;
	constexpr float FightTracerMaxDistance = 20000.0f;
	constexpr int32 FightMaxTracers = 400;
	/** Arrows and pilas left stuck in the ground or a wall: how many at most, how long each stays, and how far the
	 *  point goes in past where it hit. */
	constexpr int32 FightMaxStuckArrows = 64;
	constexpr float FightStuckArrowSeconds = 60.0f;
	constexpr float FightArrowSinkCm = 10.0f;
	/** Loose arrows and pilas (sneed 2026-12-08: "arrows, pilas etc should have weight and fall to the ground when loose
	 *  under physics when not lodged"): one only sticks where its point meets something within this far of where the sim
	 *  ended it (cm), and only coming in steeper than FightArrowStickSine (the sine of the angle to the surface, 25 degrees)
	 *  faster than FightArrowStickSpeed (cm/s); else it flies on under gravity, skids, bounces and lies on the ground. */
	constexpr float FightArrowStickLookCm = 25.0f;
	constexpr float FightArrowStickSine = 0.42f;
	constexpr float FightArrowStickSpeed = 600.0f;
	/** A loose one carries on at this share of the shot's speed (at most FightArrowLooseMaxSpeed cm/s), keeps this share of
	 *  its speed along the ground when it skids or bounces, and bounces up this share of its fall; it settles below
	 *  FightArrowSettleSpeed (cm/s). */
	constexpr float FightArrowLooseShare = 0.8f;
	constexpr float FightArrowLooseMaxSpeed = 3000.0f;
	constexpr float FightArrowSkidShare = 0.35f;
	constexpr float FightArrowBounceShare = 0.22f;
	constexpr float FightArrowSettleSpeed = 250.0f;
	/** Arrows in bodies (bows.md "Arrows in bodies"): in for this long, then on the ground this long (seconds); how deep
	 *  (cm: 1 inch through armour that stopped most of it, 5 inches into bare flesh); at most this many. */
	constexpr float FightLodgedSeconds = 60.0f;
	/** A player's shot more than this far off the body's facing waits for the body to turn (degrees), at most this long (s). */
	constexpr float FightShotFaceDegrees = 50.0f;
	constexpr float FightLobShotSeconds = 0.6f;  // a grenade launcher let go this long before it is ready still fires
	constexpr float FightTurnToShootSeconds = 0.7f;
	constexpr float FightLodgedMinCm = 2.54f;
	constexpr float FightLodgedMaxCm = 12.7f;
	constexpr int32 FightMaxLodged = 160;
	/** A lodged arrow looks this often for anything in its shaft's way (seconds). */
	constexpr float FightLodgedCheckSeconds = 0.08f;
	// A beam stays glowing this long after it lands, thinning away (game seconds).
	constexpr float FightBeamLingerSeconds = 0.18f;
	constexpr int32 FightMaxParticles = 1800;
	constexpr int32 FightMaxDecals = 160;
	constexpr float FightLightIntensity = 2500.0f;  // a rifle flash's; UGunFlashSubsystem fits it to the camera
	/** Lights riding bullets, bolts and lasers in flight (sneed 2026-12-09: "bullets have lighting as well / lasers"). */
	constexpr int32 FightTracerLightCount = 6;
	constexpr float FightTracerLightBullet = 220.0f;
	constexpr float FightTracerLightLaser = 900.0f;
	constexpr float FightTracerLightBeam = 1800.0f;
	// Cm per second of velocity change a hit gives a falling pawn, per point of damage.
	constexpr float FightImpulsePerDamage = 25.0f;
	constexpr float FightImpulseMax = 700.0f;
	// An execution (NoteExecution): the body is thrown this hard along the swing (and a little up) as it goes limp, its
	// head this fast (cm/s) along the swing and up, tumbling.
	constexpr float FightExecuteImpulse = 1400.0f;
	constexpr float FightExecuteLift = 0.35f;
	constexpr float FightExecuteHeadSpeed = 520.0f;
	constexpr float FightExecuteHeadUp = 380.0f;
	constexpr int64 FightExecuteSteps = 12;
	constexpr int32 FightMaxMachinePlates = 60;  // plates thrown off machines lying about at once
	constexpr float FightExecuteBurst = 2.5f;  // times a plain blow's electric burst  // how long after the blow the fling still applies
	// A shot or blow on a ragdoll: the struck bone's velocity change, cm/s per point of damage, and its bounds.
	constexpr float FightRagdollHitPerDamage = 40.0f;
	constexpr float FightRagdollHitMin = 250.0f;
	constexpr float FightRagdollHitMax = 900.0f;
	// A heavy thrown weapon's knock (body-weights.md): the velocity its momentum gives the struck body, m/s. At this much a
	// person staggers whatever the sim says; this much is a full flinch; a machine's jolt grows by this per m/s.
	constexpr float FightMomentumStaggerMs = 0.6f;
	constexpr float FightMomentumFullReactMs = 0.8f;
	constexpr float FightMomentumJoltPerMs = 2.0f;
	// A creature this heavy (kg) or more beats dust from the ground as its blow lands (SpawnBlowWeight).
	constexpr float FightDustFromKg = 120.0f;
	// A shot or blow on the soft flesh (MakeHuman's jiggle bones): the velocity kick, cm/s per point of damage, its
	// bounds, and how far round the hit it reaches (cm). The creator's club gives about 300 at 40 cm.
	constexpr float FightFleshKickPerDamage = 30.0f;
	constexpr float FightFleshKickMin = 180.0f;
	constexpr float FightFleshKickMax = 650.0f;
	constexpr float FightFleshKickRadius = 32.0f;

	struct FFightParticleLook
	{
		FLinearColor Color;
		bool bSphere;
	};

	FFightParticleLook FightParticleLook(EFightParticle Kind)
	{
		switch (Kind)
		{
			case EFightParticle::Dust: return {FLinearColor(0.42f, 0.34f, 0.24f), false};
			case EFightParticle::Chip: return {FLinearColor(0.32f, 0.32f, 0.34f), false};
			case EFightParticle::Spark: return {FLinearColor(1.0f, 0.62f, 0.18f), false};
			case EFightParticle::Blood: return {FLinearColor(0.42f, 0.01f, 0.01f), true};  // drops, stretched along their flight
			case EFightParticle::Smoke: return {FLinearColor(0.36f, 0.36f, 0.38f), true};  // opaque mesh, so kept small and dim
			case EFightParticle::Arc: return {FLinearColor(0.7f, 0.88f, 1.0f), false};
			default: return {FLinearColor(1.0f, 0.92f, 0.62f), true};
		}
	}

	FVector FightSimToWorldUnits(const USimSubsystem& Bridge, float X, float Y, float Z)
	{
		return Bridge.GetWorldOrigin() + FVector(X * 100.0, Y * 100.0, Z * 100.0);
	}

	/** Cm from the point (sim metres) to a hitbox shape (0 on or inside it). */
	float FightHitboxDistanceCm(const colony::HitboxView& H, float X, float Y, float Z)
	{
		const FVector P(X, Y, Z);
		if (!H.box)
		{
			const FVector A(H.ax, H.ay, H.az);
			const FVector AB = FVector(H.bx, H.by, H.bz) - A;
			const double LengthSquared = AB.SizeSquared();
			const double T = LengthSquared > 1.0e-8 ? FMath::Clamp(FVector::DotProduct(P - A, AB) / LengthSquared, 0.0, 1.0) : 0.0;
			return static_cast<float>(FMath::Max(0.0, FVector::Dist(P, A + AB * T) - H.radius) * 100.0);
		}
		const FVector Forward(H.forwardX, H.forwardY, 0.0);
		const FVector Left(-H.forwardY, H.forwardX, 0.0);
		const FVector D = P - FVector(H.ax, H.ay, H.az);
		const FVector Local(FVector::DotProduct(D, Forward), FVector::DotProduct(D, Left), D.Z);
		const FVector Outside(FMath::Max(0.0, FMath::Abs(Local.X) - H.bx), FMath::Max(0.0, FMath::Abs(Local.Y) - H.by), FMath::Max(0.0, FMath::Abs(Local.Z) - H.bz));
		return static_cast<float>(Outside.Size() * 100.0);
	}

	/** What a hit struck, for its dust (sneed 2026-12-04: dust "matched to the surface hit"): a wall's or a floor's stuff,
	 *  the ground's terrain, a tree's wood. `Tint` is set (and true returned through bTint) for a wall of coloured stone. */
	EImpactDust FightImpactDust(const USimSubsystem* Bridge, colony::ProjectileHitKind Kind, colony::Entity Target, const FVector& At, FLinearColor& Tint, bool& bTint)
	{
		bTint = false;
		if (Kind == colony::ProjectileHitKind::Plant)
		{
			return EImpactDust::Wood;
		}
		if (Kind == colony::ProjectileHitKind::Rock)
		{
			return EImpactDust::Stone;
		}
		const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
		const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
		if (!Sim || !Defs)
		{
			return Kind == colony::ProjectileHitKind::Building ? EImpactDust::Stone : EImpactDust::Soil;
		}
		const auto FromSurface = [&](const colony::Def& Def, EImpactDust Otherwise)
		{
			const std::string Surface = Def.text("visual.surface");
			if (Surface == "steel" || Surface == "plasteel" || Surface == "uranium" || Surface == "metal")
			{
				return EImpactDust::Metal;
			}
			if (Surface == "wood")
			{
				return EImpactDust::Wood;
			}
			if (!Surface.empty())
			{
				if (Def.has("visual.color"))
				{
					Tint = FLinearColor(static_cast<float>(Def.numberAt("visual.color", 0, 0.4)), static_cast<float>(Def.numberAt("visual.color", 1, 0.4)),
								 static_cast<float>(Def.numberAt("visual.color", 2, 0.4))) * 0.8f;
					bTint = true;
				}
				return EImpactDust::Stone;
			}
			return Otherwise;
		};
		if (Kind == colony::ProjectileHitKind::Building)
		{
			const colony::ThingView* Wall = Target != colony::kNoEntity ? Bridge->GetCurrentSnapshot().find(Target) : nullptr;
			if (Wall && Wall->stuff.valid())
			{
				return FromSurface(Defs->get(Wall->stuff), EImpactDust::Stone);
			}
			return Wall ? FromSurface(Defs->get(Wall->def), EImpactDust::Stone) : EImpactDust::Stone;
		}
		// The ground: its floor, else its terrain.
		const FVector Local = (At - Bridge->GetWorldOrigin()) / 100.0;
		return UBlastFxSubsystem::DustOf(*Bridge, static_cast<float>(Local.X), static_cast<float>(Local.Y), 0);
	}

	void FightText(const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImGui::TextUnformatted(Utf8.Get(), Utf8.Get() + Utf8.Length());
	}
}

bool UFightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UFightSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFightSubsystem, STATGROUP_Tickables);
}

void UFightSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Bridge;
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UFightSubsystem::OnSimEvent);
	}
	Collection.InitializeDependency<USimPawnSubsystem>();
	Collection.InitializeDependency<UProtagonistSubsystem>();
}

void UFightSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = BridgeSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	Super::Deinitialize();
}

bool UFightSubsystem::EffectsOn() const
{
	return GFightEffects.GetValueOnGameThread() != 0;
}

// ---------------------------------------------------------------------------
// The things the effects are drawn with.

UInstancedStaticMeshComponent* UFightSubsystem::MakeInstanced(UStaticMesh* Mesh)
{
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
	Component->SetStaticMesh(Mesh);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(false);
	Component->bReceivesDecals = false;
	Component->bUseAsOccluder = false;
	Component->SetupAttachment(Holder->GetRootComponent());
	Component->RegisterComponent();
	return Component;
}

int32 UFightSubsystem::FindArrowModel(const std::string& Path)
{
	if (Path.empty() || !Holder)
	{
		return -1;
	}
	const FString Key(UTF8_TO_TCHAR(Path.c_str()));
	int32 Index = ArrowModelPaths.Find(Key);
	if (Index == INDEX_NONE)
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		if (UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, *Key, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Component = MakeInstanced(Model);
			Component->SetCastShadow(true);
		}
		else
		{
			UE_LOG(LogFights, Warning, TEXT("No projectile model %s (run the GunArt commandlet); a tracer stands in"), *Key);
		}
		ArrowModelPaths.Add(Key);
		Index = ArrowModels.Add(Component);
	}
	return ArrowModels[Index] ? Index : -1;
}

int32 UFightSubsystem::FindLaserModel(const std::string& Path, bool bFriendly)
{
	const int32 Plain = FindArrowModel(Path);
	if (Plain < 0)
	{
		return -1;
	}
	const FString Key = FString(UTF8_TO_TCHAR(Path.c_str())) + (bFriendly ? TEXT("|green") : TEXT("|red"));
	int32 Index = ArrowModelPaths.Find(Key);
	if (Index != INDEX_NONE)
	{
		return ArrowModels[Index] ? Index : Plain;
	}
	// The bolt's own shape, every part of it light: a pale core inside a coloured sheath (M_GunGlow is additive, unlit and
	// held bright through the exposure, so the bolt reads as a laser by day and night).
	UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, FightLaserGlowPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* Mesh = ArrowModels[Plain] ? ArrowModels[Plain]->GetStaticMesh() : nullptr;
	if (!Glow || !Mesh)
	{
		ArrowModelPaths.Add(Key);
		ArrowModels.Add(nullptr);
		return Plain;  // without M_GunGlow the bolt keeps its own colours
	}
	const auto Solid = [this](const FLinearColor& Colour)
	{
		UTexture2D* Texture = UTexture2D::CreateTransient(1, 1, PF_B8G8R8A8);
		if (Texture && Texture->GetPlatformData() && Texture->GetPlatformData()->Mips.Num() > 0)
		{
			const FColor Pixel = Colour.ToFColor(true);
			const uint8 Bgra[4] = {Pixel.B, Pixel.G, Pixel.R, 255};
			FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
			FMemory::Memcpy(Mip.BulkData.Lock(LOCK_READ_WRITE), Bgra, 4);
			Mip.BulkData.Unlock();
			Texture->SRGB = true;
			Texture->UpdateResource();
			KeepLaserLooks.Add(Texture);
		}
		return Texture;
	};
	const FLinearColor Sheath = bFriendly ? FLinearColor(0.12f, 1.0f, 0.22f) : FLinearColor(1.0f, 0.1f, 0.06f);
	const FLinearColor Core = bFriendly ? FLinearColor(0.75f, 1.0f, 0.78f) : FLinearColor(1.0f, 0.72f, 0.66f);
	const auto Look = [this, Glow, &Solid](const FLinearColor& Colour, float Strength)
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Glow, this);
		if (UTexture2D* Texture = Solid(Colour))
		{
			Mid->SetTextureParameterValue(TEXT("EmissiveMap"), Texture);
		}
		Mid->SetScalarParameterValue(TEXT("GlowStrength"), Strength);
		KeepLaserLooks.Add(Mid);
		return Mid;
	};
	UMaterialInstanceDynamic* SheathLook = Look(Sheath, FightLaserSheathGlow);
	UMaterialInstanceDynamic* CoreLook = Look(Core, FightLaserCoreGlow);
	UInstancedStaticMeshComponent* Component = MakeInstanced(Mesh);
	Component->SetCastShadow(false);
	for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
	{
		UMaterialInterface* Was = Component->GetMaterial(Slot);
		const bool bGlowSlot = Was && Was->GetBaseMaterial() && Was->GetBaseMaterial()->GetName() == TEXT("M_GunGlow");
		Component->SetMaterial(Slot, bGlowSlot ? SheathLook : CoreLook);
	}
	ArrowModelPaths.Add(Key);
	return ArrowModels.Add(Component);
}

void UFightSubsystem::EnsureEffects()
{
	if (Holder && SolidMaterial)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	SolidMaterial = LoadObject<UMaterialInterface>(nullptr, FightSolidMaterialPath);
	if (!SolidMaterial)
	{
		UE_LOG(LogFights, Error, TEXT("Could not load %s; fight effects cannot be drawn"), FightSolidMaterialPath);
		return;
	}

	const auto MakeBox = [this](float X, float Y, float Z, const FLinearColor& Color, bool bSphere)
	{
		VisualMesh::FPart Part;
		Part.Shape = bSphere ? VisualMesh::EShape::Sphere : VisualMesh::EShape::Box;
		Part.Size = FVector3f(X, Y, Z);
		Part.Color = Color;
		TArray<VisualMesh::FPart> Parts;
		Parts.Add(Part);
		UStaticMesh* Mesh = VisualMesh::MakeMesh(this, SolidMaterial, Parts, VisualMesh::EPartSet::All, nullptr, false);
		if (Mesh)
		{
			KeepMeshes.Add(Mesh);
		}
		return Mesh;
	};

	// A tracer is a long thin box standing on z = 0, stretched to length per instance.
	TracerInstances = MakeInstanced(MakeBox(1.6f, 1.6f, 100.0f, FLinearColor(1.0f, 0.78f, 0.3f), false));
	// A beam (the charge lance): a blue sheath round a white-hot core, both 1 cm across and widened per instance.
	BeamInstances = MakeInstanced(MakeBox(1.0f, 1.0f, 100.0f, FLinearColor(0.35f, 0.75f, 1.0f), false));
	HotBeamInstances = MakeInstanced(MakeBox(1.0f, 1.0f, 100.0f, FLinearColor(1.0f, 0.24f, 0.05f), false));
	BeamCoreInstances = MakeInstanced(MakeBox(1.0f, 1.0f, 100.0f, FLinearColor(0.92f, 0.97f, 1.0f), false));
	ParticleInstances.Reset();
	for (int32 Kind = 0; Kind < static_cast<int32>(EFightParticle::Count); ++Kind)
	{
		const FFightParticleLook Look = FightParticleLook(static_cast<EFightParticle>(Kind));
		ParticleInstances.Add(MakeInstanced(Look.bSphere ? MakeBox(5.0f, 5.0f, 10.0f, Look.Color, true) : MakeBox(10.0f, 10.0f, 10.0f, Look.Color, false)));
	}

	// Spent cases (long along X): rifle brass, pistol brass, a red shotgun shell. The Codex models (batch 13, real size,
	// centred, mouth to +X) when they are imported, plain boxes until then.
	CasingInstances.Reset();
	ArrowModels.Reset();
	ArrowModelPaths.Reset();
	StuckArrows.Reset();
	LodgedArrows.Reset();
	UStaticMesh* const CaseModels[3] = {
		LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Rim3D/Generated/Buildings/CasingRifle/SM_CasingRifle.SM_CasingRifle"), nullptr, LOAD_NoWarn | LOAD_Quiet),
		LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Rim3D/Generated/Buildings/CasingPistol/SM_CasingPistol.SM_CasingPistol"), nullptr, LOAD_NoWarn | LOAD_Quiet),
		LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Rim3D/Generated/Buildings/ShotgunShell/SM_ShotgunShell.SM_ShotgunShell"), nullptr, LOAD_NoWarn | LOAD_Quiet)};
	bCasingModels = CaseModels[0] && CaseModels[1] && CaseModels[2];
	if (bCasingModels)
	{
		for (UStaticMesh* CaseModel : CaseModels)
		{
			CasingInstances.Add(MakeInstanced(CaseModel));
		}
	}
	else
	{
		CasingInstances.Add(MakeInstanced(MakeBox(2.6f, 0.75f, 0.75f, FLinearColor(0.72f, 0.5f, 0.2f), false)));
		CasingInstances.Add(MakeInstanced(MakeBox(1.9f, 0.9f, 0.9f, FLinearColor(0.72f, 0.5f, 0.2f), false)));
		CasingInstances.Add(MakeInstanced(MakeBox(6.0f, 1.9f, 1.9f, FLinearColor(0.55f, 0.06f, 0.05f), false)));
	}

	TracerLights.Reset();
	for (int32 I = 0; I < FightTracerLightCount; ++I)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.0f);
		Light->SetAttenuationRadius(450.0f);
		Light->SetCastShadows(false);
		Light->SetupAttachment(Holder->GetRootComponent());
		Light->RegisterComponent();
		Light->SetVisibility(false);
		TracerLights.Add(Light);
	}
}

void UFightSubsystem::ResetEffects()
{
	Tracers.Reset();
	Particles.Reset();
	Casings.Reset();
	StuckArrows.Reset();
	LodgedArrows.Reset();
	for (UInstancedStaticMeshComponent* Component : ArrowModels)
	{
		if (Component)
		{
			Component->ClearInstances();
		}
	}
	for (UInstancedStaticMeshComponent* Component : CasingInstances)
	{
		if (Component)
		{
			Component->ClearInstances();
		}
	}
	RecentImpulse.Reset();
	ExecutionFling.Reset();
	HitLog.Reset();
	for (TWeakObjectPtr<UDecalComponent>& Decal : Decals)
	{
		if (Decal.IsValid())
		{
			Decal->DestroyComponent();
		}
	}
	Decals.Reset();
	TreeScars.Reset();
	if (TracerInstances)
	{
		TracerInstances->ClearInstances();
	}
	if (BeamInstances)
	{
		BeamInstances->ClearInstances();
	}
	if (BeamCoreInstances)
	{
		BeamCoreInstances->ClearInstances();
	}
	if (HotBeamInstances)
	{
		HotBeamInstances->ClearInstances();
	}
	for (UInstancedStaticMeshComponent* Component : ParticleInstances)
	{
		if (Component)
		{
			Component->ClearInstances();
		}
	}
}

// ---------------------------------------------------------------------------
// Sim events.

void UFightSubsystem::OnSimEvent(const colony::Event& Event)
{
	// Stealth: an enemy that has just been alerted gets a "!" over its head for a moment.
	if (Event.type == colony::EventType::PawnAction && Event.action == colony::PawnAction::Alert)
	{
		++AlertEventsSeen;
		if (Event.amount >= 2.0f)
		{
			AlertFlash.Add(entt::to_integral(Event.thing), 0.0f);
		}
		else
		{
			AlertFlash.Remove(entt::to_integral(Event.thing));
		}
		return;
	}
	if (Event.type == colony::EventType::ShotFired)
	{
		OnShotFired(Event);
	}
	else if (Event.type == colony::EventType::ProjectileHit)
	{
		OnProjectileHit(Event);
	}
	else if (Event.type == colony::EventType::BodyImpact)
	{
		OnBodyImpact(Event);
	}
	else if (Event.type == colony::EventType::PawnGibbed)
	{
		// A corpse's bare trunk burst (body-health.md part F, "Trunks burst"): its chunks fly and the body goes.
		if (const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
		{
			if (ASimPawnActor* Actor = Pawns->FindPawn(Event.thing))
			{
				GibsThrown += Actor->BurstIntoGibs(Event.amount);
				++TrunksBurst;
			}
		}
	}
	else if (Event.type == colony::EventType::Explosion)
	{
		// Your own blast (a rocket, a launcher shell, a grenade): the hurt that follow it in this step get damage numbers
		// over them, as your bullets do (sneed 2026-12-03).
		const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		const USimSubsystem* Bridge = BridgeSource.Get();
		if (Bridge && Protagonist && Protagonist->IsDirectMode() && Event.target != colony::kNoEntity && Protagonist->GetControlled() == Event.target)
		{
			MyBlastStep = Bridge->GetSteps();
			MyBlastAt = FVector2D(Event.x, Event.y);
			MyBlastRadius = Event.amount;
		}
	}
	if ((Event.type == colony::EventType::PawnInjured || Event.type == colony::EventType::PawnPartLost) && MyBlastStep >= 0)
	{
		const USimSubsystem* Bridge = BridgeSource.Get();
		const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		const FVector2D Where(Event.cell.x + 0.5f, Event.cell.y + 0.5f);
		if (Bridge && Bridge->GetSteps() == MyBlastStep && Protagonist && Event.thing != Protagonist->GetControlled() && Event.amount > 0.0f &&
			FVector2D::Distance(Where, MyBlastAt) <= MyBlastRadius + 2.0f)
		{
			BlastHurt.FindOrAdd(entt::to_integral(Event.thing)) += Event.amount;
		}
	}
	if (Event.type == colony::EventType::PawnDowned || Event.type == colony::EventType::PawnDied || Event.type == colony::EventType::PawnPartLost)
	{
		// The hit that did this was checked against hitboxes that are already gone or lying down: not a fair check.
		const USimSubsystem* Bridge = BridgeSource.Get();
		for (FFightHitRecord& Record : HitLog)
		{
			if (Bridge && Record.Pawn == Event.thing && Record.GameSeconds == Bridge->GetSteps())
			{
				Record.MissCm = -1.0f;
			}
		}
	}
}

void UFightSubsystem::OnShotFired(const colony::Event& Event)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	++ShotsSeen;
	if (!Bridge || !EffectsOn())
	{
		return;
	}
	EnsureEffects();
	FVector Muzzle = FightSimToWorldUnits(*Bridge, Event.x, Event.y, Event.z);
	// One of the starship's guns (docs/design/starship.md): its own flash at its own muzzle, not the pilot's.
	if (UStarshipSubsystem* Starship = GetWorld()->GetSubsystem<UStarshipSubsystem>(); Starship && Starship->DrawShot(Event, Muzzle))
	{
		if (Tracers.Num() < FightMaxTracers)
		{
			FFightTracer& Tracer = Tracers.AddDefaulted_GetRef();
			Tracer.Id = Event.target;
			Tracer.Start = Muzzle;
			Tracer.bFriendly = true;
			++TracersSpawned;
		}
		return;
	}
	// The bullet leaves from the drawn gun's muzzle (sneed): the flash and the tracer start there and fly to where the
	// sim's bullet lands. An arrow leaves from the nocked arrow's point, with no flash (docs/design/bows.md).
	const colony::ThingView* ShooterView = Bridge->GetCurrentSnapshot().find(Event.thing);
	// A vehicle's gun fired by its rider: not the one in the rider's own hands.
	const bool bOtherGun = ShooterView && ShooterView->weapon.valid() && Event.def.valid() && ShooterView->weapon != Event.def;
	const UWeaponDrawSubsystem* BowDraw = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
	FVector ArrowTip;
	const bool bBow = BowDraw && BowDraw->GetBowArrowTip(Event.thing, ArrowTip);
	FVector PilaTip;
	const bool bPilaThrow = !bBow && BowDraw && BowDraw->GetThrownTip(Event.thing, PilaTip);
	if (bBow && FVector::Dist(ArrowTip, Muzzle) < 160.0)
	{
		Muzzle = ArrowTip;
		++MuzzleShots;
		++ArrowsFromBow;
	}
	else if (bPilaThrow && FVector::Dist(PilaTip, Muzzle) < 250.0)
	{
		// A thrown pila leaves from the point of the one in the hand (sneed 2026-12-04), no flash.
		Muzzle = PilaTip;
		++MuzzleShots;
		++PilasFromHand;
	}
	else if (!bBow && !bOtherGun && FindDrawnMuzzle(Event.thing, Muzzle))
	{
		++MuzzleShots;
	}
	else if (Event.thing == colony::kNoEntity)
	{
		// A guard robot's gun: nobody's hands, its own turned barrel.
		if (const URobotSubsystem* Robots = GetWorld()->GetSubsystem<URobotSubsystem>())
		{
			FVector Tip;
			Muzzle = Robots->FindMuzzle(Muzzle, Tip) ? Tip : Muzzle;
		}
	}
	// A war machine's gun (sneed 2026-12-03: "miltors dont have any gun muzzle flash, nor do scorchers who are supposed
	// to spew out a stream of sustained napalm"): a flame stream from a flamethrower, a big flash from the rest.
	const USimAnimalSubsystem* Machines = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	const ASimAnimalActor* Machine = Machines ? Machines->FindAnimal(Event.thing) : nullptr;
	// The gun that fired is the event's own (a turret, a robot or a machine's gun is in nobody's hands).
	const colony::DefId GunId = Event.def.valid() ? Event.def : ShooterView ? ShooterView->weapon : colony::DefId{};
	const colony::Def* GunDef = GunId.valid() && Bridge->GetDefs() ? &Bridge->GetDefs()->get(GunId) : nullptr;
	// The incinerator (visual.flameStream "napalm", sneed 2026-12-06) throws liquid burning gel, in anyone's hands.
	const bool bNapalm = GunDef && GunDef->text("visual.flameStream") == "napalm";
	if (GunDef && ShooterView && (GunDef->flag("visual.flameStream") || bNapalm))
	{
		const FVector Facing = Machine ? Machine->GetActorForwardVector()
			: FVector(ShooterView->facingX, ShooterView->facingY, 0.0f).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		FVector Target = Muzzle + Facing * (bNapalm ? 1200.0f : 400.0f);
		// Where the sim's shot is going, when it is in flight: the stream follows it.
		if (bNapalm && Event.target != colony::kNoEntity)
		{
			for (const colony::ProjectileView& Shot : Bridge->GetCurrentSnapshot().projectiles)
			{
				if (Shot.id == Event.target)
				{
					const FVector Way = FVector(Shot.vx, Shot.vy, 0.0f).GetSafeNormal(UE_SMALL_NUMBER, Facing);
					Target = Muzzle + Way * 1200.0f;
					break;
				}
			}
		}
		if (ShooterView->fightTarget != colony::kNoEntity && Bridge->GetBlendedLocation(ShooterView->fightTarget, Target))
		{
			Target.Z += 70.0;
		}
		UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
		if (Blast && (bNapalm ? Blast->SpawnNapalmStream(Muzzle, Target, 2.0f / 30.0f) : Blast->SpawnFlameStream(Muzzle, Target, 2.0f / 30.0f)))
		{
			++Flashes;
			return;  // the stream is the shot: no bullet tracer, no casing
		}
	}
	if (!bBow && !bPilaThrow)
	{
		// Which way the gun points: along the shot itself; else at the shooter's target, else the way it faces.
		FVector Aim = Machine ? Machine->GetActorForwardVector()
			: ShooterView ? FVector(ShooterView->facingX, ShooterView->facingY, 0.0f).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector)
			: FVector::ForwardVector;
		FVector Target;
		if (ShooterView && ShooterView->fightTarget != colony::kNoEntity && Bridge->GetBlendedLocation(ShooterView->fightTarget, Target))
		{
			Aim = (Target + FVector(0.0, 0.0, Machine ? 100.0 : 110.0) - Muzzle).GetSafeNormal(UE_SMALL_NUMBER, Aim);
		}
		if (Event.target != colony::kNoEntity)
		{
			for (const colony::ProjectileView& Shot : Bridge->GetCurrentSnapshot().projectiles)
			{
				if (Shot.id == Event.target)
				{
					Aim = FVector(Shot.vx, Shot.vy, Shot.vz).GetSafeNormal(UE_SMALL_NUMBER, Aim);
					break;
				}
			}
		}
		// Every gun's flash and its light by one rule (docs/design/gun-flash.md).
		colony::draw::GunFlashLook Look = Bridge->GetDefs() ? colony::draw::gunFlashOf(*Bridge->GetDefs(), GunId, ShooterView && ShooterView->faction == 1)
			: colony::draw::GunFlashLook{};
		if (Machine && Look.kind == colony::draw::FlashKind::Powder)
		{
			// A war machine's gun is at least as big as the machine says.
			Look = colony::draw::powderFlash(FMath::Max(Look.sizeCm, FMath::Clamp(Machine->GetDrawLengthCm() * 0.35f, 35.0f, 90.0f)));
		}
		if (UGunFlashSubsystem* GunFlash = GetWorld()->GetSubsystem<UGunFlashSubsystem>(); GunFlash && Look.kind != colony::draw::FlashKind::None)
		{
			++Flashes;
			GunFlash->Fire(entt::to_integral(Event.thing) + 1u, Muzzle, Aim, Look);  // + 1: nobody (all ones) becomes 0
		}
	}
	EjectCasing(Event);
	if (Tracers.Num() < FightMaxTracers)
	{
		FFightTracer Tracer;
		Tracer.Id = Event.target;
		Tracer.Shooter = Event.thing;
		Tracer.Start = Muzzle;
		if (const colony::ThingView* Shooter = Bridge->GetCurrentSnapshot().find(Event.thing); Shooter && Shooter->weapon.valid() && Bridge->GetDefs())
		{
			const double BeamWidth = Bridge->GetDefs()->get(Shooter->weapon).number("visual.beam.width", 0.0);
			if (BeamWidth > 0.0)
			{
				Tracer.bBeam = true;
				Tracer.bHotBeam = Bridge->GetDefs()->get(Shooter->weapon).flag("visual.beam.hot");
				Tracer.BeamWidthCm = static_cast<float>(BeamWidth * 100.0);
			}
			const colony::Def& WeaponDef = Bridge->GetDefs()->get(Shooter->weapon);
			Tracer.bPlasma = WeaponDef.flag("visual.plasma") || WeaponDef.text("verbs.0.defaultProjectile").find("Charge") != std::string::npos;
		}
		// Lasers: green from the player's side, red from everyone else (raiders, mechanoids, wild things).
		Tracer.bFriendly = ShooterView ? ShooterView->faction == 1 : false;
		Tracers.Add(Tracer);
		++TracersSpawned;
	}
}

void UFightSubsystem::OnProjectileHit(const colony::Event& Event)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	++HitsSeen;
	const bool bOnPawn = Event.hit == colony::ProjectileHitKind::Pawn || Event.hit == colony::ProjectileHitKind::Armor;
	if (bOnPawn)
	{
		// Does the hit point lie on the body the sim says was hit? (the hitbox debug view's number)
		++PawnHitsSeen;
		FFightHitRecord Record;
		Record.Pawn = Event.target;
		Record.Kind = Event.hit;
		Record.Part = Event.part;
		Record.Amount = Event.amount;
		Record.Where = FVector(Event.x, Event.y, Event.z);
		Record.GameSeconds = Bridge->GetSteps();
		Record.MissCm = DistanceToHitboxesCm(Event.target, Event.x, Event.y, Event.z);
		Record.StockCm = Record.MissCm;
		if (const colony::ThingView* Hit = Bridge->GetCurrentSnapshot().find(Event.target))
		{
			Record.SimAt = FVector(Hit->x, Hit->y, 0.0f);
			Record.SimYaw = FMath::RadiansToDegrees(FMath::Atan2(Hit->facingY, Hit->facingX));
		}
		// The player's shots hit the body as drawn (docs/design/aiming.md "Shots go where the crosshair is"): a hit on the
		// drawn body counts as on the body, whichever is nearer.
		if (const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
		{
			if (const ASimPawnActor* Actor = Pawns->FindPawn(Event.target))
			{
				const double Drawn = Actor->DistanceToDrawnBodyCm(FightSimToWorldUnits(*Bridge, Event.x, Event.y, Event.z));
				Record.DrawnCm = static_cast<float>(Drawn);
				Record.DrawnAt = Actor->GetActorLocation();
				Record.DrawnYaw = Actor->GetActorRotation().Yaw;
				// The spot is on the drawn body when the trigger is pulled; by the time the bullet arrives (a step or two) the
				// body has moved on in its clip and the wobble from the shot before springs back (PC: 7 to 8 cm at worst,
				// drawn and sim positions and yaws equal). That much is allowed before it counts as a miss.
				const float Allowed = static_cast<float>(FMath::Max(0.0, Drawn - FightDrawnDriftCm));
				if (Drawn >= 0.0 && (Record.MissCm < 0.0f || Allowed < Record.MissCm))
				{
					Record.MissCm = Allowed;
				}
			}
		}
		if (HitLog.Num() < 512)
		{
			HitLog.Add(Record);
		}
	}
	if (!EffectsOn())
	{
		return;
	}
	EnsureEffects();

	const FVector Where = FightSimToWorldUnits(*Bridge, Event.x, Event.y, Event.z);
	for (FFightTracer& Tracer : Tracers)
	{
		if (Tracer.Id == Event.thing)
		{
			Tracer.bEnded = true;
			Tracer.End = Where;
			Tracer.HitKind = Event.hit;
			Tracer.Target = Event.target;
			Tracer.Part = Event.part;
			Tracer.Amount = Event.amount;
			return;
		}
	}
	// A bullet nobody drew (a loaded game, too many tracers): the impact happens at once.
	FFightTracer Immediate;
	Immediate.Id = Event.thing;
	Immediate.Start = Where;
	Immediate.Dir = -FVector::UpVector;
	Immediate.End = Where;
	Immediate.bEnded = true;
	Immediate.HitKind = Event.hit;
	Immediate.Target = Event.target;
	Immediate.Part = Event.part;
	Immediate.Amount = Event.amount;
	SpawnImpact(Immediate);
}

FString UFightSubsystem::DescribeWorstHit() const
{
	const FFightHitRecord* Worst = nullptr;
	for (const FFightHitRecord& Record : HitLog)
	{
		if (Record.MissCm >= 0.0f && (!Worst || Record.MissCm > Worst->MissCm))
		{
			Worst = &Record;
		}
	}
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Worst || !Bridge)
	{
		return FString();
	}
	const FVector HitWorld = FightSimToWorldUnits(*Bridge, Worst->Where.X, Worst->Where.Y, Worst->Where.Z);
	const FVector SimWorld = FightSimToWorldUnits(*Bridge, Worst->SimAt.X, Worst->SimAt.Y, 0.0f);
	FString Part = FString::FromInt(Worst->Part);
	if (const colony::ThingView* Hit = Bridge->GetCurrentSnapshot().find(Worst->Pawn); Hit && Bridge->GetSim() && Worst->Part >= 0)
	{
		const std::vector<colony::BodyPartInfo> Parts = Bridge->GetSim()->health().bodyParts(Hit->def);
		if (Worst->Part < static_cast<int32>(Parts.size()))
		{
			Part = UTF8_TO_TCHAR(Parts[static_cast<size_t>(Worst->Part)].label.c_str());
		}
	}
	return FString::Printf(TEXT("worst hit: pawn %u part %s at sim (%.2f, %.2f, %.2f); %.1f cm from the sim hitboxes, %.1f cm from the drawn body; ")
		TEXT("drawn body at (%.0f, %.0f) yaw %.0f, sim pawn at (%.0f, %.0f) yaw %.0f (world cm): %.1f cm apart, %.0f deg apart; hit %.0f cm above the drawn feet"),
		static_cast<uint32>(entt::to_integral(Worst->Pawn)), *Part, Worst->Where.X, Worst->Where.Y, Worst->Where.Z, Worst->StockCm, Worst->DrawnCm,
		Worst->DrawnAt.X, Worst->DrawnAt.Y, Worst->DrawnYaw, SimWorld.X, SimWorld.Y, Worst->SimYaw, FVector::Dist2D(Worst->DrawnAt, SimWorld),
		FMath::Abs(FRotator::NormalizeAxis(Worst->DrawnYaw - Worst->SimYaw)), HitWorld.Z - Worst->DrawnAt.Z);
}

float UFightSubsystem::DistanceToHitboxesCm(colony::Entity Pawn, float X, float Y, float Z) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim())
	{
		return -1.0f;
	}
	std::vector<colony::HitboxView> Boxes;
	if (!Bridge->GetSim()->combat().hitboxesOf(Pawn, Boxes) || Boxes.empty())
	{
		return -1.0f;
	}
	float Best = TNumericLimits<float>::Max();
	for (const colony::HitboxView& Box : Boxes)
	{
		Best = FMath::Min(Best, FightHitboxDistanceCm(Box, X, Y, Z));
	}
	return Best;
}

// ---------------------------------------------------------------------------
// Making effects.

void UFightSubsystem::SpawnBurst(EFightParticle Kind, const FVector& At, const FVector& Direction, int32 Count, float Speed, float Spread, float SizeCm, float Life, float Gravity)
{
	for (int32 I = 0; I < Count && Particles.Num() < FightMaxParticles; ++I)
	{
		FParticle Particle;
		Particle.Kind = Kind;
		Particle.Position = At;
		Particle.Velocity = (Direction.GetSafeNormal() + Random.VRand() * Spread).GetSafeNormal() * Speed * Random.FRandRange(0.4f, 1.0f);
		Particle.SizeCm = SizeCm * Random.FRandRange(0.6f, 1.2f);
		Particle.Life = Life * Random.FRandRange(0.6f, 1.1f);
		Particle.Gravity = Gravity;
		Particle.Drag = Kind == EFightParticle::Smoke ? 1.5f : 0.6f;
		Particles.Add(Particle);
	}
}

// Grit and paint knocked off plate: a faint grey puff of the photographed smoke, never the old boxes (sneed 2026-12-04).
void UFightSubsystem::SpawnMetalDust(const FVector& At, const FVector& Back, float Strength)
{
	if (UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
	{
		Blast->AddSurfaceImpact(At, Back, Back, Strength, EImpactDust::Metal);
	}
}

void UFightSubsystem::SpawnMachineDebris(const FVector& At)
{
	SpawnBurst(EFightParticle::Spark, At, FVector::UpVector, 14, 520.0f, 0.9f, 2.5f, 0.5f, 980.0f);
	SpawnMetalDust(At, FVector::UpVector, 1.2f);
	SpawnBurst(EFightParticle::Arc, At, FVector::UpVector, 6, 300.0f, 1.0f, 2.0f, 0.25f, 0.0f);
	// The part's plating comes away too and clatters to the ground (sneed 2026-12-03: "lose plate parts").
	SpawnMachinePlates(At, 2, 1.0f);
	if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>(); Sounds && Sounds->HasCue(TEXT("Hit_Blunt_Steel")))
	{
		Sounds->PlayCue(TEXT("Hit_Blunt_Steel"), At);
	}
}

void UFightSubsystem::SpawnMachineHit(const FVector& At, const FVector& Direction, EMachineHit Kind, float Amount)
{
	++MachineHits;
	const FVector Dir = Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector Back = (-Dir + FVector::UpVector * 0.25f).GetSafeNormal();
	const float Strength = FMath::Clamp(Amount / 15.0f, 0.5f, 2.5f);
	FLinearColor Flash(1.0f, 0.78f, 0.45f);
	float FlashScale = 0.6f;
	switch (Kind)
	{
		case EMachineHit::Bullet:
			// A round off plate: a tight bright cone back the way it came, a few slower embers, a fleck of paint.
			SpawnBurst(EFightParticle::Spark, At, Back, FMath::RoundToInt(14.0f * Strength), 900.0f, 0.45f, 2.2f, 0.25f, 980.0f);
			SpawnBurst(EFightParticle::Spark, At, Back, FMath::RoundToInt(5.0f * Strength), 300.0f, 0.9f, 3.0f, 0.6f, 980.0f);
			SpawnMetalDust(At, Back, 0.5f);
			break;
		case EMachineHit::Sharp:
		{
			// An edge dragged across plate: a long fan of sparks thrown along the cut, sideways to the blow.
			const FVector Along = FVector::CrossProduct(Dir, FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
			SpawnBurst(EFightParticle::Spark, At, (Along + Back * 0.4f).GetSafeNormal(), FMath::RoundToInt(22.0f * Strength), 700.0f, 0.35f, 2.4f, 0.4f, 980.0f);
			SpawnBurst(EFightParticle::Spark, At, (-Along + Back * 0.4f).GetSafeNormal(), FMath::RoundToInt(8.0f * Strength), 500.0f, 0.4f, 2.0f, 0.35f, 980.0f);
			SpawnMetalDust(At, Back, 0.6f);
			FlashScale = 0.8f;
			break;
		}
		case EMachineHit::Blunt:
			// A club or hammer on plate: a heavy burst all round the blow, grit and paint knocked off, a puff of dust.
			SpawnBurst(EFightParticle::Spark, At, Back, FMath::RoundToInt(26.0f * Strength), 620.0f, 1.0f, 3.0f, 0.45f, 980.0f);
			SpawnMetalDust(At, Back, Strength);
			FlashScale = 1.2f;
			break;
	}
	// The Codex spark shower over the particle sparks, and now and then a wire shorting in blue arcs (sneed 2026-12-04).
	if (UBlastFxSubsystem* FxBlast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
	{
		FxBlast->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, At + Back * 6.0f, 70.0f * Strength, 0.5f, FLinearColor::White, 1.4f);
		if (Random.FRand() < (Kind == EMachineHit::Blunt ? 0.45f : 0.2f))
		{
			FxBlast->SpawnFx(UBlastFxSubsystem::EFx::ElectricArc, At + Back * 4.0f, 50.0f * Strength, 0.3f, FLinearColor(0.7f, 0.85f, 1.0f), 1.3f);
		}
	}
	// A heavy hit sometimes cooks off something inside: a small burst of flame and smoke (sneed 2026-12-03).
	if (Amount >= 14.0f && Random.FRand() < FMath::Clamp(Amount / 60.0f, 0.15f, 0.5f))
	{
		if (UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
		{
			Blast->SpawnSmallBurst(At + Back * 8.0f, 0.3f);
		}
	}
	FlashLight(At + Back * 15.0f, Flash, FightLightIntensity * FlashScale * Strength);
}

void UFightSubsystem::SpawnMachinePlates(const FVector& At, int32 Count, float SizeScale)
{
	UWorld* World = GetWorld();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!World || !Cube)
	{
		return;
	}
	const float Size = FMath::Clamp(SizeScale, 0.4f, 3.0f);
	for (int32 i = 0; i < Count; ++i)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		const FVector Out = FVector(Random.FRandRange(-1.0f, 1.0f), Random.FRandRange(-1.0f, 1.0f), Random.FRandRange(0.6f, 1.4f)).GetSafeNormal();
		// Flown by the gib's own sums (the drawn ground has no physics shape, so a physics plate fell through it and was
		// never seen landing): it tumbles, bounces and lies flat on the sim's ground.
		AGoreGibActor* Plate = World->SpawnActor<AGoreGibActor>(AGoreGibActor::StaticClass(), FTransform(FRotator(Random.FRandRange(0.0f, 360.0f), Random.FRandRange(0.0f, 360.0f), 0.0f), At + Out * 15.0f * Size), Params);
		if (!Plate)
		{
			continue;
		}
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Plate);
		Mesh->SetupAttachment(Plate->GetRootComponent());
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// Cube is 1 m: a plate 18 to 34 cm long, 12 to 22 wide, 1.5 thick.
		const FVector PlateScale = FVector(Random.FRandRange(0.18f, 0.34f), Random.FRandRange(0.12f, 0.22f), 0.015f) * Size;
		Mesh->SetRelativeScale3D(PlateScale);
		Mesh->RegisterComponent();
		if (Paint)
		{
			if (UMaterialInstanceDynamic* Dark = UMaterialInstanceDynamic::Create(Paint, Mesh))
			{
				const float Grey = Random.FRandRange(0.05f, 0.14f);
				Dark->SetVectorParameterValue(TEXT("Color"), FLinearColor(Grey, Grey * 1.02f, Grey * 1.08f));
				Mesh->SetMaterial(0, Dark);
			}
		}
		Plate->SetRestAxis(FVector::UpVector);  // it comes to rest lying flat
		Plate->SetMade(colony::loose::Kind::Metal);
		Plate->Throw(Out * Random.FRandRange(350.0f, 650.0f), FRotator(Random.FRandRange(-720.0f, 720.0f), Random.FRandRange(-720.0f, 720.0f), Random.FRandRange(-360.0f, 360.0f)),
			static_cast<float>(PlateScale.Z) * 50.0f + 0.5f, false);
		Plate->SetLifeSpan(45.0f);
		MachinePlates.Add(Plate);
		++MachinePlatesThrown;
	}
	MachinePlates.RemoveAll([](const TWeakObjectPtr<AActor>& One) { return !One.IsValid(); });
	while (MachinePlates.Num() > FightMaxMachinePlates)
	{
		if (AActor* Old = MachinePlates[0].Get())
		{
			Old->Destroy();
		}
		MachinePlates.RemoveAt(0);
	}
}

void UFightSubsystem::SpawnMachineDamageFx(const FVector& At, float Severity)
{
	const float S = FMath::Clamp(Severity, 0.0f, 1.0f);
	SpawnBurst(EFightParticle::Spark, At, FVector::UpVector, FMath::RoundToInt(3.0f + 9.0f * S), 380.0f, 1.0f, 2.0f, 0.4f, 980.0f);
	SpawnMetalDust(At, FVector::UpVector, 0.4f + 0.6f * S);  // photographed grit, never the old mesh puffs (sneed 2026-12-09)
	if (S > 0.5f && Random.FRand() < S - 0.3f)
	{
		SpawnBurst(EFightParticle::Arc, At, FVector::UpVector, 4, 240.0f, 1.2f, 2.0f, 0.15f, 0.0f);
	}
}

void UFightSubsystem::SpawnMachineBreakdown(const FVector& At, float SizeScale)
{
	const float Size = FMath::Clamp(SizeScale, 0.5f, 3.0f);
	SpawnBurst(EFightParticle::Spark, At, FVector::UpVector, FMath::RoundToInt(40.0f * Size), 700.0f, 1.2f, 3.0f, 0.7f, 980.0f);
	SpawnBurst(EFightParticle::Arc, At, FVector::UpVector, FMath::RoundToInt(12.0f * Size), 420.0f, 1.4f, 3.0f, 0.3f, 0.0f);
	SpawnMetalDust(At, FVector::UpVector, 1.5f * Size);
	SpawnMachinePlates(At, FMath::RoundToInt(3.0f + 2.0f * Size), Size);
	FlashLight(At, FLinearColor(0.6f, 0.75f, 1.0f), FightLightIntensity * 2.0f * Size);
	if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
	{
		Sounds->PlayCue(Sounds->HasCue(TEXT("Animal_Mech_Death")) ? TEXT("Animal_Mech_Death") : TEXT("Zap_Big"), At);
		if (Sounds->HasCue(TEXT("Zap_Big")))
		{
			Sounds->PlayCue(TEXT("Zap_Big"), At);
		}
	}
}

void UFightSubsystem::FlashLight(const FVector& At, const FLinearColor& Color, float Intensity)
{
	if (UGunFlashSubsystem* GunFlash = GetWorld()->GetSubsystem<UGunFlashSubsystem>())
	{
		GunFlash->Glint(At, Color, Intensity / FightLightIntensity);
	}
}

void UFightSubsystem::UpdateTracerLights(const TArray<TPair<FVector, FLinearColor>>& Glows, const TArray<float>& Strengths)
{
	if (TracerLights.IsEmpty())
	{
		return;
	}
	// The nearest glows to the camera get the lights (a handful is all a firefight needs; far ones would not show).
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	const FVector Eye = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;
	// As bright as the camera needs to see them (docs/design/gun-flash.md).
	const UGunFlashSubsystem* GunFlash = GetWorld()->GetSubsystem<UGunFlashSubsystem>();
	const float ForCamera = GunFlash && !Glows.IsEmpty() ? GunFlash->GetLightScale() : 1.0f;
	TArray<int32> Order;
	Order.Reserve(Glows.Num());
	for (int32 I = 0; I < Glows.Num(); ++I)
	{
		Order.Add(I);
	}
	Order.Sort([&Glows, &Eye](int32 A, int32 B) { return FVector::DistSquared(Glows[A].Key, Eye) < FVector::DistSquared(Glows[B].Key, Eye); });
	for (int32 L = 0; L < TracerLights.Num(); ++L)
	{
		UPointLightComponent* Light = TracerLights[L].Get();
		if (!Light)
		{
			continue;
		}
		if (!Order.IsValidIndex(L))
		{
			if (Light->IsVisible())
			{
				Light->SetVisibility(false);
			}
			continue;
		}
		const int32 G = Order[L];
		Light->SetWorldLocation(Glows[G].Key);
		Light->SetLightColor(Glows[G].Value);
		Light->SetIntensity(Strengths[G] * ForCamera);
		if (!Light->IsVisible())
		{
			Light->SetVisibility(true);
		}
	}
}

// An arrow that struck a body stays in it (sneed 2026-12-03: "arrows get lodged in pawns, they penetrate say 1-5 inches
// depending on armour to sharp, more = less"; docs/design/bows.md "Arrows in bodies"). How deep: the share of the arrow's
// own damage that got through (the sim's armour took the rest), 1 inch for a blow the armour stopped, 5 into bare flesh.
void UFightSubsystem::LodgeArrow(const FFightTracer& Tracer)
{
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Victim = Pawns ? Pawns->FindPawn(Tracer.Target) : nullptr;
	const USkeletalMeshComponent* Mesh = Victim ? HoldDraw::VisibleMesh(*Victim) : nullptr;
	if (!Mesh || !ArrowModels.IsValidIndex(Tracer.Model))
	{
		return;
	}
	const FVector Dir = Tracer.Dir.GetSafeNormal().IsNearlyZero() ? FVector::ForwardVector : Tracer.Dir.GetSafeNormal();
	// The point of entry on the drawn skin, else where the sim's arrow struck.
	FVector Entry = Tracer.End;
	DrawnHit::FResult OnSkin;
	bool bSkeleton = false;
	if (Victim->TraceDrawnBody(Tracer.End - Dir * 80.0f, Dir, 140.0, OnSkin, bSkeleton))
	{
		Entry = OnSkin.Point;
	}
	const float Through = Tracer.HitKind == colony::ProjectileHitKind::Armor ? 0.0f
		: Tracer.BaseDamage > 0.01f ? FMath::Clamp(Tracer.Amount / Tracer.BaseDamage, 0.0f, 1.0f) : 0.7f;
	const float Depth = FMath::Lerp(FightLodgedMinCm, FightLodgedMaxCm, Through);
	const FVector Tip = Entry + Dir * Depth;
	FVector BoneAt;
	const FName Bone = Mesh->FindClosestBone(Tip, &BoneAt);
	if (Bone.IsNone())
	{
		return;
	}
	if (LodgedArrows.Num() >= FightMaxLodged)
	{
		LodgedArrows.RemoveAt(0);  // the oldest goes
	}
	FLodgedArrow& Lodged = LodgedArrows.AddDefaulted_GetRef();
	Lodged.Model = Tracer.Model;
	Lodged.Pawn = Tracer.Target;
	Lodged.Bone = Bone;
	Lodged.TipCm = Tracer.TipCm;
	Lodged.LengthCm = Tracer.ModelLengthCm > 1.0f ? Tracer.ModelLengthCm : Tracer.TipCm * 2.0f;
	Lodged.DepthCm = Depth;
	Lodged.World = FTransform(FRotationMatrix::MakeFromX(Dir).ToQuat(), Tip - Dir * Tracer.TipCm);
	FTransform BoneWorld = Mesh->GetSocketTransform(Bone, RTS_World);
	BoneWorld.SetScale3D(FVector::OneVector);
	Lodged.InBone = Lodged.World.GetRelativeTransform(BoneWorld);
	Lodged.CheckIn = FightLodgedCheckSeconds;
	Lodged.InSeconds = Tracer.LodgeSeconds;
	++ArrowsLodged;
}

void UFightSubsystem::DropGlancedArrow(const FFightTracer& Tracer)
{
	if (!ArrowModels.IsValidIndex(Tracer.Model))
	{
		return;
	}
	if (LodgedArrows.Num() >= FightMaxLodged)
	{
		LodgedArrows.RemoveAt(0);
	}
	const FVector Dir = Tracer.Dir.GetSafeNormal().IsNearlyZero() ? FVector::ForwardVector : Tracer.Dir.GetSafeNormal();
	FLodgedArrow& Glanced = LodgedArrows.AddDefaulted_GetRef();
	Glanced.Model = Tracer.Model;
	Glanced.Pawn = Tracer.Target;
	Glanced.State = 1;
	Glanced.TipCm = Tracer.TipCm;
	Glanced.LengthCm = Tracer.ModelLengthCm > 1.0f ? Tracer.ModelLengthCm : Tracer.TipCm * 2.0f;
	// It struck point first and bounced back a little, turning as it goes.
	Glanced.World = FTransform(FRotationMatrix::MakeFromX(Dir).ToQuat(), Tracer.End - Dir * Tracer.TipCm);
	Glanced.Velocity = -Dir * 120.0 + FVector(FMath::FRandRange(-60.0f, 60.0f), FMath::FRandRange(-60.0f, 60.0f), 140.0f);
	++ArrowsGlanced;
}

void UFightSubsystem::AddStuckArrow(int32 Model, const FVector& Point, const FVector& Dir, float TipCm)
{
	if (StuckArrows.Num() >= FightMaxStuckArrows)
	{
		StuckArrows.RemoveAt(0);  // the oldest goes
	}
	FStuckArrow& Stuck = StuckArrows.AddDefaulted_GetRef();
	Stuck.Model = Model;
	Stuck.At = FTransform(FRotationMatrix::MakeFromX(Dir).ToQuat(), Point - Dir * FMath::Max(0.0f, TipCm - FightArrowSinkCm));
}

void UFightSubsystem::StickOrLooseArrow(const FFightTracer& Tracer)
{
	if (!ArrowModels.IsValidIndex(Tracer.Model))
	{
		return;
	}
	const FVector Dir = Tracer.Dir.GetSafeNormal().IsNearlyZero() ? FVector::ForwardVector : Tracer.Dir.GetSafeNormal();
	const float Speed = FMath::Clamp(Tracer.Speed * FightArrowLooseShare, FightArrowStickSpeed, FightArrowLooseMaxSpeed);
	// Its point into what the sim says it struck: the ground, a wall, a tree, as drawn here (the sim's ground and the drawn
	// one can differ, and a shot that ran out of range ends in the air: PC picture 2026-12-08, pilas lying on nothing).
	UWorld* World = GetWorld();
	FHitResult Hit;
	FCollisionQueryParams Params(TEXT("ArrowStick"), false);
	const FVector From = Tracer.End - Dir * (Tracer.TipCm + FightArrowStickLookCm);
	const FVector To = Tracer.End + Dir * FightArrowStickLookCm;
	const bool bSurface = World && World->LineTraceSingleByChannel(Hit, From, To, ECC_WorldStatic, Params) && !Cast<ASimPawnActor>(Hit.GetActor());
	if (bSurface && FVector::DotProduct(-Dir, Hit.ImpactNormal) >= FightArrowStickSine)
	{
		AddStuckArrow(Tracer.Model, Hit.ImpactPoint, Dir, Tracer.TipCm);
		return;
	}
	if (LodgedArrows.Num() >= FightMaxLodged)
	{
		LodgedArrows.RemoveAt(0);
	}
	FLodgedArrow& Loose = LodgedArrows.AddDefaulted_GetRef();
	Loose.Model = Tracer.Model;
	Loose.Pawn = colony::kNoEntity;
	Loose.State = 1;
	Loose.TipCm = Tracer.TipCm;
	Loose.LengthCm = Tracer.ModelLengthCm > 1.0f ? Tracer.ModelLengthCm : Tracer.TipCm * 2.0f;
	if (bSurface)
	{
		// Too shallow to bite: it skids on along the surface, losing most of its speed, and tumbles.
		const FVector Along = (Dir - Hit.ImpactNormal * FVector::DotProduct(Dir, Hit.ImpactNormal)).GetSafeNormal();
		Loose.World = FTransform(FRotationMatrix::MakeFromX(Dir).ToQuat(), Hit.ImpactPoint + Hit.ImpactNormal * 2.0 - Dir * Tracer.TipCm);
		Loose.Velocity = Along * (Speed * FightArrowSkidShare) + Hit.ImpactNormal * (Speed * FightArrowBounceShare * 0.5f);
		Loose.Bounces = 1;
		++ArrowsSkidded;
		return;
	}
	// Nothing there: it flies on point first under gravity until it comes down.
	Loose.bFlying = true;
	Loose.World = FTransform(FRotationMatrix::MakeFromX(Dir).ToQuat(), Tracer.End - Dir * Tracer.TipCm);
	Loose.Velocity = Dir * Speed;
	++ArrowsFlownOn;
}

void UFightSubsystem::UpdateLodgedArrows(float GameDelta, TArray<TArray<FTransform>>& ByArrowModel)
{
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	UWorld* World = GetWorld();
	TArray<FLodgedArrow> Pieces;
	for (int32 Index = LodgedArrows.Num() - 1; Index >= 0; --Index)
	{
		FLodgedArrow& Arrow = LodgedArrows[Index];
		Arrow.Age += GameDelta;
		if (Arrow.State == 0)
		{
			const ASimPawnActor* Victim = Pawns ? Pawns->FindPawn(Arrow.Pawn) : nullptr;
			const USkeletalMeshComponent* Mesh = Victim ? HoldDraw::VisibleMesh(*Victim) : nullptr;
			if (!Mesh || Mesh->GetBoneIndex(Arrow.Bone) == INDEX_NONE || Arrow.Age >= (Arrow.InSeconds > 0.0f ? Arrow.InSeconds : FightLodgedSeconds))
			{
				// Worked loose (or its body is gone): it falls.
				Arrow.State = 1;
				Arrow.Age = 0.0f;
				Arrow.Velocity = FVector::ZeroVector;
			}
			else
			{
				FTransform BoneWorld = Mesh->GetSocketTransform(Arrow.Bone, RTS_World);
				BoneWorld.SetScale3D(FVector::OneVector);
				FTransform Placed = Arrow.InBone * BoneWorld;
				Placed.SetScale3D(Arrow.World.GetScale3D());
				Arrow.World = Placed;
				// Snapped where its shaft meets a tree, a wall or a rock as the body goes by (sneed 2026-12-03: "if you have one
				// in your leg and you run by a tree the arrow breaks where you go back it"): the stub stays, the rest falls.
				Arrow.CheckIn -= GameDelta;
				if (Arrow.CheckIn <= 0.0f && Arrow.Keep > 0.2f && World)
				{
					Arrow.CheckIn = FightLodgedCheckSeconds;
					const FVector Way = Placed.GetRotation().GetAxisX();
					const FVector Tip = Placed.GetLocation() + Way * Arrow.TipCm;
					const FVector Entry = Tip - Way * Arrow.DepthCm;
					const FVector Back = Tip - Way * (Arrow.LengthCm * Arrow.Keep);
					FHitResult Hit;
					FCollisionQueryParams Params(TEXT("LodgedArrow"), false, Victim);
					if (FVector::Dist(Entry, Back) > 2.0 && World->LineTraceSingleByChannel(Hit, Entry, Back, ECC_WorldStatic, Params) && !Cast<ASimPawnActor>(Hit.GetActor()))
					{
						const float Out = static_cast<float>(FMath::Max(1.5, FVector::Dist(Entry, Hit.ImpactPoint)));
						const float NewKeep = FMath::Clamp((Arrow.DepthCm + Out) / Arrow.LengthCm, 0.05f, Arrow.Keep);
						// The broken-off rear: the rest of the length, falling from where it was.
						FLodgedArrow Piece = Arrow;
						Piece.State = 1;
						Piece.Age = 0.0f;
						Piece.bPiece = true;
						Piece.Keep = Arrow.Keep - NewKeep;
						Piece.Velocity = FVector(0.0, 0.0, 50.0) - Way * 80.0;
						const FVector PieceFront = Tip - Way * (Arrow.LengthCm * NewKeep);
						Piece.World = FTransform(Placed.GetRotation(), PieceFront - Way * (Arrow.LengthCm * Piece.Keep * 0.5), FVector(Piece.Keep, 1.0, 1.0));
						Pieces.Add(Piece);
						Arrow.Keep = NewKeep;
						++ArrowsSnapped;
					}
				}
			}
		}
		if (Arrow.State == 1)
		{
			// Loose (sneed 2026-12-08: weight, falls under physics): under gravity until it meets something. One still flying
			// point first turns with its flight and sticks where its point meets the ground steeply and fast enough; else it
			// bounces, skids and comes to lie flat on the surface it landed on.
			const FVector From = Arrow.World.GetLocation();
			Arrow.Velocity.Z -= 980.0 * GameDelta;
			const FVector To = From + Arrow.Velocity * GameDelta;
			const FVector Heading = Arrow.Velocity.GetSafeNormal();
			if (Arrow.bFlying && !Heading.IsNearlyZero())
			{
				Arrow.World.SetRotation(FRotationMatrix::MakeFromX(Heading).ToQuat());
			}
			const FVector Way = Arrow.World.GetRotation().GetAxisX();
			// A flying one leads with its point; a tumbling one with its middle.
			const FVector Lead = Arrow.bFlying ? Way * Arrow.TipCm : FVector::ZeroVector;
			FHitResult Hit;
			FCollisionQueryParams Params(TEXT("LodgedArrowFall"), false);
			const FVector Flat = Way.GetSafeNormal2D().IsNearlyZero() ? FVector::ForwardVector : Way.GetSafeNormal2D();
			const FQuat Lying = FQuat::Slerp(Arrow.World.GetRotation(), FRotationMatrix::MakeFromX(Flat).ToQuat(), FMath::Clamp(GameDelta * 6.0f, 0.0f, 1.0f));
			if (World && GameDelta > 0.0f && World->LineTraceSingleByChannel(Hit, From + Lead + FVector(0.0, 0.0, 2.0), To + Lead - FVector(0.0, 0.0, 1.0), ECC_WorldStatic, Params) &&
				!Cast<ASimPawnActor>(Hit.GetActor()))
			{
				const double SpeedNow = Arrow.Velocity.Size();
				const double Steep = FVector::DotProduct(-Heading, Hit.ImpactNormal);
				if (Arrow.bFlying && Arrow.Keep >= 0.999f && Steep >= FightArrowStickSine && SpeedNow >= FightArrowStickSpeed)
				{
					AddStuckArrow(Arrow.Model, Hit.ImpactPoint, Heading, Arrow.TipCm);
					if (ByArrowModel.IsValidIndex(Arrow.Model))
					{
						ByArrowModel[Arrow.Model].Add(StuckArrows.Last().At);
					}
					LodgedArrows.RemoveAt(Index);
					continue;
				}
				const FVector Normal = Hit.ImpactNormal.IsNearlyZero() ? FVector::UpVector : Hit.ImpactNormal;
				const double Into = FVector::DotProduct(Arrow.Velocity, Normal);
				const FVector Along = Arrow.Velocity - Normal * Into;
				if (SpeedNow > FightArrowSettleSpeed && Arrow.Bounces < 3)
				{
					// A bounce: up off the surface a little, on along it slower, tumbling from now on.
					Arrow.Velocity = Along * FightArrowSkidShare - Normal * (Into * FightArrowBounceShare);
					Arrow.World.SetLocation(Hit.ImpactPoint - Lead + Normal * 2.0);
					Arrow.bFlying = false;
					++Arrow.Bounces;
				}
				else
				{
					// Lying on whatever it came down on, along its slope.
					FVector OnGround = (Way - Normal * FVector::DotProduct(Way, Normal)).GetSafeNormal();
					if (OnGround.IsNearlyZero())
					{
						OnGround = FVector::CrossProduct(Normal, FVector::RightVector).GetSafeNormal();
					}
					Arrow.State = 2;
					Arrow.Age = 0.0f;
					Arrow.bFlying = false;
					Arrow.World = FTransform(FRotationMatrix::MakeFromXZ(OnGround, Normal).ToQuat(), Hit.ImpactPoint - Lead + Normal * 0.6, Arrow.World.GetScale3D());
				}
			}
			else if (Arrow.Age > 10.0f)
			{
				LodgedArrows.RemoveAt(Index);
				continue;
			}
			else
			{
				Arrow.World = FTransform(Arrow.bFlying ? Arrow.World.GetRotation() : Lying, To, Arrow.World.GetScale3D());
			}
		}
		if (Arrow.State == 2 && Arrow.Age >= FightLodgedSeconds)
		{
			LodgedArrows.RemoveAt(Index);
			continue;
		}
		if (!ByArrowModel.IsValidIndex(Arrow.Model))
		{
			continue;
		}
		// Drawn squeezed along its length to the share kept: a stub keeps its point where it was, a piece its rear.
		FTransform Drawn = Arrow.World;
		if (Arrow.Keep < 0.999f && Arrow.State == 0)
		{
			const FVector Way = Drawn.GetRotation().GetAxisX();
			const FVector Tip = Drawn.GetLocation() + Way * Arrow.TipCm;
			Drawn = FTransform(Drawn.GetRotation(), Tip - Way * (Arrow.TipCm * Arrow.Keep), FVector(Arrow.Keep, 1.0, 1.0));
		}
		ByArrowModel[Arrow.Model].Add(Drawn);
	}
	for (const FLodgedArrow& Piece : Pieces)
	{
		LodgedArrows.Add(Piece);
	}
}

void UFightSubsystem::SpawnImpact(const FFightTracer& Tracer)
{
	++Impacts;
	++ImpactsByKind[FMath::Clamp(static_cast<int32>(Tracer.HitKind), 0, 7)];
	const FVector Dir = Tracer.Dir.GetSafeNormal().IsNearlyZero() ? -FVector::UpVector : Tracer.Dir.GetSafeNormal();
	const FVector Back = -Dir;
	PushSeveredPieces(Tracer.Start, Tracer.End + Dir * 20.0f, Dir, Tracer.Amount);
	// The sim's point lies on its hitbox, which a slim drawn body may sit inside: on a body hit, where the bullet's line
	// first meets the drawn body (the animated mannequin's physics shapes, which the MakeHuman body follows), so the
	// wound and the spray come out of the skin where it was shot.
	FVector At = Tracer.End;
	if ((Tracer.HitKind == colony::ProjectileHitKind::Pawn || Tracer.HitKind == colony::ProjectileHitKind::Armor) && Tracer.bDirKnown)
	{
		if (const USimPawnSubsystem* SnapPawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
		{
			FVector OnSkin;
			ASimPawnActor* Victim = SnapPawns->FindPawn(Tracer.Target);
			if (Victim && Victim->TraceDrawnBody(Tracer.End - Dir * 80.0f, Tracer.End + Dir * 60.0f, OnSkin))
			{
				At = OnSkin;
				++SnappedHits;
				LastBodyHits.Add(entt::to_integral(Tracer.Target), At);
			}
		}
	}
	// A charge or pulse bolt bursts as plasma where it lands, whatever it struck (sneed 2026-12-04: real effects).
	if (Tracer.bPlasma && Tracer.HitKind != colony::ProjectileHitKind::Field)
	{
		if (UBlastFxSubsystem* PlasmaFx = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
		{
			PlasmaFx->SpawnFx(UBlastFxSubsystem::EFx::PlasmaImpact, At - Dir * 5.0f, FMath::Clamp(Tracer.Amount * 6.0f, 60.0f, 140.0f), 0.45f, FLinearColor(0.55f, 0.9f, 1.0f), 1.8f);
		}
	}
	// Your bullet passed through a body lying on the ground (a dead one, which the sim no longer counts, or a downed one
	// whose ragdoll lies off its hitboxes): the blood, a wound and a push, where the line met the body. Cosmetic; the sim
	// decided the bullet's hit, and a dead body has nothing left for it to decide.
	if (Tracer.HitKind != colony::ProjectileHitKind::Pawn && Tracer.HitKind != colony::ProjectileHitKind::Armor)
	{
		SpawnBodyThroughHit(Tracer);
	}
	switch (Tracer.HitKind)
	{
		case colony::ProjectileHitKind::Ground:
		case colony::ProjectileHitKind::Rock:
		case colony::ProjectileHitKind::Building:
		case colony::ProjectileHitKind::Plant:
		{
			// Photographed dust in the colour of what was struck, for every gun, bow and blade (sneed 2026-12-04: "still
			// do white uncolored polygons hitting ground etc environment, fix this for all weapons everywhere to be photo
			// realistic dust"). The old clods and chips were boxes in a flat vertex colour, lit white by the sun.
			FLinearColor Tint;
			bool bTint = false;
			const EImpactDust Dust = FightImpactDust(BridgeSource.Get(), Tracer.HitKind, Tracer.Target, At, Tint, bTint);
			const float Strength = FMath::Clamp(Tracer.Amount / 12.0f, 0.5f, 2.0f);
			const bool bFlat = Tracer.HitKind == colony::ProjectileHitKind::Ground;
			const FVector Normal = bFlat ? FVector::UpVector : (Back + FVector::UpVector * 0.3f).GetSafeNormal();
			++SurfaceDusts;
			UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
			// No mesh puff when the photo dust can't be drawn (sneed 2026-12-09: "no more!").
			if (Blast)
			{
				Blast->AddSurfaceImpact(At, Normal, Back, Strength, Dust, bTint ? &Tint : nullptr);
			}
			if (Dust == EImpactDust::Metal)
			{
				SpawnBurst(EFightParticle::Spark, At, Back + FVector::UpVector * 0.3f, 10, 520.0f, 0.7f, 2.2f, 0.35f, 980.0f);
			}
			// What your shot or blow did to the wall, door or tree, in its own colour (sneed 2026-12-09).
			if (Tracer.Amount > 0.0f && Tracer.HitKind != colony::ProjectileHitKind::Ground)
			{
				if (const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
					Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() == Tracer.Shooter)
				{
					AddDamageNumber(Tracer, false, false, true);
				}
			}
			if (Tracer.HitKind == colony::ProjectileHitKind::Plant)
			{
				// A hole, chips and, as the tree weakens, cracks (sneed 2026-12-07).
				SpawnTreeMark(At, Dir, Tracer.Amount);
				SpawnWoodChips(At, Back, FMath::Clamp(FMath::RoundToInt(3.0f + Tracer.Amount * 0.25f), 3, 9));
			}
			else if (Dust == EImpactDust::Stone && !bFlat)
			{
				SpawnBurst(EFightParticle::Spark, At, Back, 3, 450.0f, 0.6f, 2.0f, 0.25f, 980.0f);
			}
			break;
		}
		case colony::ProjectileHitKind::Field:
		{
			// Stopped by a force field (docs/design/field-bubble.md): the bubble itself lights up there, and a few sparks of the
			// shot glance off sideways. No wound, the sim dealt none.
			const FVector Side = FVector::CrossProduct(Dir, FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
			SpawnBurst(EFightParticle::Arc, At, Back, 3, 220.0f, 0.25f, 1.4f, 0.2f, 0.0f);
			SpawnBurst(EFightParticle::Spark, At, (Side + Back * 0.5f).GetSafeNormal(), 4, 520.0f, 0.5f, 1.6f, 0.3f, 980.0f);
			SpawnBurst(EFightParticle::Spark, At, (-Side + Back * 0.5f).GetSafeNormal(), 4, 520.0f, 0.5f, 1.6f, 0.3f, 980.0f);
			if (UFieldBubbleSubsystem* Bubbles = GetWorld()->GetSubsystem<UFieldBubbleSubsystem>())
			{
				Bubbles->StrikeAt(At);
			}
			break;
		}
		case colony::ProjectileHitKind::Armor:
			SpawnBurst(EFightParticle::Spark, At, Back, 12, 560.0f, 0.9f, 3.0f, 0.35f, 980.0f);
			if (const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
			{
				if (ASimPawnActor* Actor = Pawns->FindPawn(Tracer.Target))
				{
					Actor->PlayHitReaction(Dir, 0.3f);
					++HitReactionsPlayed;
					// Stopped by the armour, but the body still feels it: a small wobble where it landed (body-health.md part E).
					if (const USimSubsystem* KickBridge = BridgeSource.Get())
					{
						Actor->KickZone(*KickBridge, Tracer.Part, At, Dir, 0.25f);
						++ZoneKicks;
					}
				}
			}
			if (const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
				Protagonist && Protagonist->IsDirectMode() && (Protagonist->GetControlled() == Tracer.Shooter || Protagonist->GetControlled() == Tracer.Target))
			{
				AddDamageNumber(Tracer, true, Protagonist->GetControlled() == Tracer.Target);
			}
			break;
		case colony::ProjectileHitKind::Pawn:
		{
			// A machine bleeds no blood: sparks and grit by what struck it, and the body jolts (sneed 2026-12-03).
			if (const USimSubsystem* MachineBridge = BridgeSource.Get(); MachineBridge && MachineBridge->GetDefs())
			{
				const colony::Snapshot& MachineSnap = MachineBridge->GetCurrentSnapshot();
				const colony::ThingView* Struck = MachineSnap.find(Tracer.Target);
				if (Struck && Struck->def.valid() && MachineBridge->GetDefs()->get(Struck->def).text("race.intelligence") == "Mechanoid")
				{
					EMachineHit Kind = EMachineHit::Bullet;
					if (Tracer.Id == colony::kNoEntity)
					{
						Kind = EMachineHit::Blunt;
						const colony::ThingView* Hitter = MachineSnap.find(Tracer.Shooter);
						if (Hitter && Hitter->weapon.valid())
						{
							const std::string Slot = colony::soundSlot(MachineBridge->GetDefs()->get(Hitter->weapon), "hit");
							Kind = Slot == "Flesh_Cut" || Slot == "Flesh_Stab" ? EMachineHit::Sharp : EMachineHit::Blunt;
						}
					}
					SpawnMachineHit(At, Dir, Kind, Tracer.Amount);
					if (const USimAnimalSubsystem* Machines = GetWorld()->GetSubsystem<USimAnimalSubsystem>())
					{
						if (ASimAnimalActor* Machine = Machines->FindAnimal(Tracer.Target))
						{
							// A heavy pila knocks even a machine (its momentum against the machine's weight; a 240 kg scyther
							// takes about 0.3 m/s from one).
							const float MachineKg = colony::bodyMassKg(MachineBridge->GetDefs()->get(Struck->def));
							const float Shove = Tracer.MomentumKgMs > 0.0f ? FMath::Clamp(Tracer.MomentumKgMs / MachineKg * FightMomentumJoltPerMs, 0.0f, 1.5f) : 0.0f;
							Machine->Jolt(Dir, FMath::Clamp(Tracer.Amount / 20.0f, 0.2f, 1.5f) * (Kind == EMachineHit::Blunt ? 1.6f : 1.0f) + Shove);
						}
					}
					break;
				}
			}
			// Blood: UBloodSubsystem's spray, wounds and bleeding (docs/design/blood.md); the old bursts and decals if its
			// assets are missing or Blood.Enabled is 0.
			UBloodSubsystem* Blood = GetWorld()->GetSubsystem<UBloodSubsystem>();
			const bool bFullBlood = Blood && Blood->IsReady();
			if (!bFullBlood)
			{
				const float Wound = FMath::Clamp(Tracer.Amount / 15.0f, 0.6f, 2.0f);
				SpawnBurst(EFightParticle::Blood, At, Dir + FVector::UpVector * 0.15f, FMath::RoundToInt(22.0f * Wound), 420.0f, 0.45f, 5.0f, 0.9f, 980.0f);
				SpawnBurst(EFightParticle::Blood, At, Back + FVector::UpVector * 0.3f, FMath::RoundToInt(8.0f * Wound), 200.0f, 0.6f, 4.0f, 0.6f, 980.0f);
				SpawnBurst(EFightParticle::Blood, At, Dir, 14, 110.0f, 0.9f, 6.0f, 0.45f, 120.0f);
			}
			float Strength = FMath::Clamp(Tracer.Amount / 20.0f, 0.35f, 1.0f);
			// The velocity a heavy thrown weapon gives the body it strikes (m/s): a pila into a 70 kg person, about 1.
			const USimSubsystem* StaggerBridge = BridgeSource.Get();
			const colony::ThingView* HitView = StaggerBridge && StaggerBridge->GetSim() ? StaggerBridge->GetCurrentSnapshot().find(Tracer.Target) : nullptr;
			if (const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
			{
				ASimPawnActor* Actor = Pawns->FindPawn(Tracer.Target);
				float Knock = 0.0f;
				if (Actor && Tracer.MomentumKgMs > 0.0f && StaggerBridge && StaggerBridge->GetDefs() && HitView && HitView->def.valid())
				{
					Knock = Tracer.MomentumKgMs / colony::bodyMassKg(StaggerBridge->GetDefs()->get(HitView->def), Actor->GetOwnScale());
					Strength = FMath::Max(Strength, FMath::Clamp(Knock / FightMomentumFullReactMs, 0.0f, 1.0f));
				}
				if (Actor)
				{
					// The struck zone is knocked along the hit and wobbles back, whatever else the body does: small hits
					// that stagger nothing too (body-health.md part E). First, so the react below knows where it landed.
					if (StaggerBridge)
					{
						Actor->KickZone(*StaggerBridge, Tracer.Part, At, Dir, FMath::Clamp(Tracer.Amount / 20.0f, 0.25f, 1.0f));
						++ZoneKicks;
					}
					// A react on the upper body (a stumble when the sim staggered it, or any shot to the head: sneed
					// 2026-11-27, "when I shoot someone esp in the head the body staggers") over legs that keep what they
					// were doing; the arms stay as they were (no arm thrown up), and the lean goes on top, full for the head.
					const bool bHeadHit = Actor->GetLastKickZone() == ESimPawnZone::Head;
					// Not over a clip the sim plays on the whole body (an attack, its own stagger, a get-up): a second clip on
					// top restarted every hit and the body flickered (sneed 2026-11-28); the lean below still shows the hit.
					if (HitView && !HitView->downed && !HitView->dead && !HitView->motionClip.valid() &&
						HitView->meleePhase == colony::MeleePhase::Ready && !Actor->IsInMotionClip() &&
						Actor->PlayHitClip(Dir, HitView->staggeredFor > 0 || bHeadHit || Knock >= FightMomentumStaggerMs))
					{
						++HitClipsPlayed;
					}
					Actor->PlayHitReaction(Dir, bHeadHit ? 1.0f : Strength);
					++HitReactionsPlayed;
					// A blade going down into a body on the ground (a finisher, an impale, a stab at the downed or a corpse)
					// leaves it where it lies, pinned under the blow, with far more blood (sneed 2026-11-28: "it punts them
					// suddenly; they don't move and I'm goring them").
					const bool bGored = Tracer.Id == colony::kNoEntity && (Actor->IsRagdoll() || (HitView && (HitView->downed || HitView->dead || HitView->knockedDown)));
					if (bGored)
					{
						Actor->PinRagdoll(1.5f);
						++GoredBlows;
					}
					// A body lying limp (a corpse, the knocked out) jolts where it was hit: the struck bone is knocked
					// along the shot or blow, a little up, and the ragdoll wakes (sneed, 2026-11-22).
					else if (Actor->IsRagdoll())
					{
						const float JoltSpeed = FMath::Clamp(Tracer.Amount * FightRagdollHitPerDamage, FightRagdollHitMin, FightRagdollHitMax);
						Actor->PushRagdollAt(At, (Dir.GetSafeNormal() + FVector::UpVector * 0.35f).GetSafeNormal() * JoltSpeed);
						Actor->PushRagdollMomentum(Dir + FVector::UpVector * 0.2f, Tracer.MomentumKgMs);
						++RagdollHitPushes;
					}
					// Feathers fly from a winged body, more for a harder hit.
					Actor->SprayFeathers(At, Dir, Tracer.Amount);
					// The soft flesh where it landed jiggles, the living and the dead alike (sneed 2026-11-27).
					Actor->KickFlesh(At, Dir.GetSafeNormal() * FMath::Clamp(Tracer.Amount * FightFleshKickPerDamage, FightFleshKickMin, FightFleshKickMax), FightFleshKickRadius);
				}
				if (bFullBlood)
				{
					FBloodHit Hit;
					Hit.At = At;
					Hit.Direction = Dir;
					Hit.Kind = EBloodWound::Auto;
					// A bullet unless the sim said otherwise (a blow's MeleeHit comes through here too, from SpawnMeleeImpact).
					Hit.Fallback = Tracer.Id != colony::kNoEntity ? EBloodWound::Gunshot : EBloodWound::Blunt;
					Hit.Damage = Tracer.Amount;
					Hit.Victim = Tracer.Target;
					Hit.Part = Tracer.Part;
					Hit.Mesh = Actor ? Actor->GetDecalMesh() : nullptr;
					const bool bGoreSpray = Actor && Tracer.Id == colony::kNoEntity && (Actor->IsRagdoll() || (HitView && (HitView->downed || HitView->dead)));
					if (bGoreSpray)
					{
						Hit.Force = 2.5f;  // the hardest spray there is
					}
					Blood->AddHit(Hit);
					if (bGoreSpray)
					{
						// The blade going in and the blood coming back up out of the wound: a second spray up and back.
						FBloodHit Up = Hit;
						Up.Direction = (FVector::UpVector * 1.4f - Dir.GetSafeNormal()).GetSafeNormal();
						Up.Damage = Hit.Damage * 0.6f;
						Blood->AddHit(Up);
					}
				}
				else if (Actor)
				{
					SpawnBodyDecal(*Actor, At, Dir, Tracer.Amount);
					SpawnGroundDecal(FVector(At.X, At.Y, Actor->GetActorLocation().Z), FMath::Clamp(14.0f + Tracer.Amount * 1.2f, 16.0f, 40.0f));
				}
			}
			const bool bLyingBlow = Tracer.Id == colony::kNoEntity && HitView && (HitView->downed || HitView->dead || HitView->knockedDown);
			if (const USimSubsystem* Bridge = BridgeSource.Get(); Bridge && !bLyingBlow)
			{
				RecentImpulse.Add(entt::to_integral(Tracer.Target), TPair<FVector, int64>(Dir * FMath::Min(Tracer.Amount * FightImpulsePerDamage, FightImpulseMax), Bridge->GetSteps()));
			}
			if (const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>(); Protagonist && Protagonist->IsDirectMode())
			{
				if (Protagonist->GetControlled() == Tracer.Shooter)
				{
					HitMarkerSeconds = 0.18f;
					++HitMarkers;
					AddDamageNumber(Tracer, false, false);
				}
				else if (Protagonist->GetControlled() == Tracer.Target)
				{
					// What a hit took from you, in red.
					AddDamageNumber(Tracer, false, true);
				}
			}
			break;
		}
		default:
			break;
	}
}

void UFightSubsystem::TrimDecals()
{
	Decals.RemoveAll([](const TWeakObjectPtr<UDecalComponent>& Decal) { return !Decal.IsValid(); });
	while (Decals.Num() > FightMaxDecals)
	{
		if (Decals[0].IsValid())
		{
			Decals[0]->DestroyComponent();
		}
		Decals.RemoveAt(0);
	}
}

void UFightSubsystem::SpawnBodyThroughHit(const FFightTracer& Tracer)
{
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Protagonist || !Protagonist->IsDirectMode() || Protagonist->GetControlled() != Tracer.Shooter || !Bridge || !Bridge->GetSim() || !Tracer.bDirKnown)
	{
		return;
	}
	const FVector Dir = Tracer.Dir.GetSafeNormal();
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FightBodyThrough), false);
	TArray<FHitResult> Hits;
	GetWorld()->LineTraceMultiByObjectType(Hits, Tracer.Start, Tracer.End + Dir * 20.0f, Objects, Params);
	for (const FHitResult& Hit : Hits)
	{
		ASimPawnActor* Actor = Cast<ASimPawnActor>(Hit.GetActor());
		const colony::ThingView* View = Actor ? Bridge->GetCurrentSnapshot().find(Actor->GetThing()) : nullptr;
		if (!View || (!View->dead && !View->downed))
		{
			continue;
		}
		const FVector At = Hit.ImpactPoint;
		SpawnBurst(EFightParticle::Blood, At, Dir + FVector::UpVector * 0.3f, 14, 300.0f, 0.5f, 4.0f, 0.7f, 980.0f);
		SpawnBurst(EFightParticle::Blood, At, -Dir + FVector::UpVector * 0.4f, 6, 160.0f, 0.6f, 3.5f, 0.5f, 980.0f);
		SpawnBodyDecal(*Actor, At, Dir, 10.0f);
		Actor->KickFlesh(At, Dir.GetSafeNormal() * FMath::Clamp(Tracer.Amount * FightFleshKickPerDamage, FightFleshKickMin, FightFleshKickMax), FightFleshKickRadius);
		if (UPrimitiveComponent* Body = Hit.GetComponent(); Body && Body->IsSimulatingPhysics(Hit.BoneName))
		{
			FVector Push = Dir * 6000.0f;
			Push.Z = FMath::Max(Push.Z, 0.0);  // never into the ground under a lying body (sneed 2026-11-23)
			Body->AddImpulseAtLocation(Push, At, Hit.BoneName);
		}
		++BodyThroughHits;
		return;
	}
}

bool UFightSubsystem::EnsureDecalMaterials()
{
	if (!bDecalMaterialTried)
	{
		bDecalMaterialTried = true;
		DecalBase = LoadObject<UMaterialInterface>(nullptr, FightDecalMaterialPath);
		if (DecalBase)
		{
			WoundMaterial = UMaterialInstanceDynamic::Create(DecalBase, this);
			WoundMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.45f, 0.012f, 0.012f));
			PoolMaterial = UMaterialInstanceDynamic::Create(DecalBase, this);
			PoolMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.32f, 0.006f, 0.006f));
			// Fresh wood under the bark is pale; the hole and the cracks are dark shadowed splits.
			WoodTornMaterial = UMaterialInstanceDynamic::Create(DecalBase, this);
			WoodTornMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.50f, 0.36f, 0.20f));
			WoodHoleMaterial = UMaterialInstanceDynamic::Create(DecalBase, this);
			WoodHoleMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.025f, 0.017f, 0.010f));
		}
		else
		{
			bDecalMaterialMissing = true;
			UE_LOG(LogFights, Warning, TEXT("%s is missing, so there are no wound decals (UnrealEditor-Cmd.exe Rim3D.uproject -run=FightMaterials)"), FightDecalMaterialPath);
		}
	}
	return DecalBase != nullptr;
}

void UFightSubsystem::SpawnTreeMark(const FVector& At, const FVector& Direction, float Amount)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim || !EnsureDecalMaterials() || !WoodTornMaterial || !WoodHoleMaterial)
	{
		return;
	}
	const FVector Local = (At - Bridge->GetWorldOrigin()) / 100.0;
	const colony::CellPos Cell{FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y), 0};
	if (!Sim->map().inBounds(Cell) || !Sim->plants().has(Cell))
	{
		return;
	}
	FTreeScar& Scar = TreeScars.FindOrAdd(static_cast<int64>(Cell.x) + static_cast<int64>(Cell.y) * 65536);
	// Into the trunk: level, along the shot, the decal's X axis; a random roll so no two holes look alike.
	FVector Into = FVector(Direction.X, Direction.Y, 0.0f).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FRotator Facing(0.0f, Into.Rotation().Yaw, Random.FRandRange(0.0f, 360.0f));
	const float Torn = FMath::Clamp(3.5f + Amount * 0.15f, 3.5f, 7.0f);
	const auto Place = [&](UMaterialInstanceDynamic* Material, const FVector& Size, const FVector& Where, const FRotator& Turn)
	{
		UDecalComponent* Decal = UGameplayStatics::SpawnDecalAtLocation(GetWorld(), Material, Size, Where, Turn, 0.0f);
		if (Decal)
		{
			Decal->SetFadeScreenSize(0.0f);
			Decals.Add(Decal);
			Scar.Marks.Add(Decal);
		}
		return Decal != nullptr;
	};
	Place(WoodTornMaterial, FVector(10.0f, Torn, Torn * Random.FRandRange(0.7f, 1.3f)), At - Into * 4.0f, Facing);
	Place(WoodHoleMaterial, FVector(10.0f, Torn * 0.35f, Torn * 0.35f), At - Into * 4.0f, Facing);
	++TreeMarks;
	// Cracks up and down the trunk as it loses hit points: one per sixth of its hit points gone.
	const int32 Max = FMath::Max(1, Sim->plants().maxHitPoints(Cell));
	const float Lost = 1.0f - static_cast<float>(Sim->plants().hitPoints(Cell)) / static_cast<float>(Max);
	const int32 Want = FMath::Clamp(FMath::FloorToInt32(Lost * 6.0f), 0, 6);
	while (Scar.Cracks < Want)
	{
		++Scar.Cracks;
		++TreeCracks;
		// A long thin split along the grain, round the side the shots came from, at about the height they struck.
		const float Around = Random.FRandRange(-50.0f, 50.0f);
		const FVector Side = Into.RotateAngleAxis(Around, FVector::UpVector);
		const FVector Where = At + FVector(0.0f, 0.0f, Random.FRandRange(-40.0f, 60.0f)) - Side * 4.0f;
		const float Length = Random.FRandRange(18.0f, 45.0f) * (0.7f + 0.3f * static_cast<float>(Scar.Cracks));
		Place(WoodHoleMaterial, FVector(10.0f, Random.FRandRange(0.8f, 1.6f), FMath::Min(Length, 120.0f)), Where,
			FRotator(0.0f, Side.Rotation().Yaw, Random.FRandRange(-8.0f, 8.0f)));
		Place(WoodTornMaterial, FVector(10.0f, Random.FRandRange(2.0f, 3.0f), FMath::Min(Length, 120.0f) * 0.9f), Where, FRotator(0.0f, Side.Rotation().Yaw, 0.0f));
	}
	TrimDecals();
}

void UFightSubsystem::UpdateTreeScars(float DeltaTime)
{
	TreeScarClock += DeltaTime;
	if (TreeScarClock < 1.0f || TreeScars.IsEmpty())
	{
		return;
	}
	TreeScarClock = 0.0f;
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	for (auto It = TreeScars.CreateIterator(); It; ++It)
	{
		const colony::CellPos Cell{static_cast<int32>(It.Key() % 65536), static_cast<int32>(It.Key() / 65536), 0};
		It.Value().Marks.RemoveAll([](const TWeakObjectPtr<UDecalComponent>& Mark) { return !Mark.IsValid(); });
		if (Sim->map().inBounds(Cell) && Sim->plants().has(Cell) && !It.Value().Marks.IsEmpty())
		{
			continue;
		}
		for (TWeakObjectPtr<UDecalComponent>& Mark : It.Value().Marks)
		{
			if (Mark.IsValid())
			{
				Mark->DestroyComponent();
			}
		}
		++TreeScarsCleaned;
		It.RemoveCurrent();
	}
}

void UFightSubsystem::SpawnWoodChips(const FVector& At, const FVector& Back, int32 Count)
{
	UWorld* World = GetWorld();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!World || !Cube)
	{
		return;
	}
	for (int32 i = 0; i < Count; ++i)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		const FVector Out = (Back + Random.VRand() * 0.6f + FVector::UpVector * 0.3f).GetSafeNormal();
		AGoreGibActor* Chip = World->SpawnActor<AGoreGibActor>(AGoreGibActor::StaticClass(),
			FTransform(FRotator(Random.FRandRange(0.0f, 360.0f), Random.FRandRange(0.0f, 360.0f), 0.0f), At + Out * 3.0f), Params);
		if (!Chip)
		{
			continue;
		}
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Chip);
		Mesh->SetupAttachment(Chip->GetRootComponent());
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->CastShadow = false;
		// A sliver along the grain: 2 to 7 cm long, under 1.5 cm wide, a few mm thick.
		const FVector ChipScale(Random.FRandRange(0.02f, 0.07f), Random.FRandRange(0.005f, 0.015f), Random.FRandRange(0.002f, 0.005f));
		Mesh->SetRelativeScale3D(ChipScale);
		Mesh->RegisterComponent();
		if (Paint)
		{
			if (UMaterialInstanceDynamic* Wood = UMaterialInstanceDynamic::Create(Paint, Mesh))
			{
				const float Tone = Random.FRandRange(0.75f, 1.1f);
				Wood->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.42f * Tone, 0.30f * Tone, 0.17f * Tone));
				Mesh->SetMaterial(0, Wood);
			}
		}
		Chip->SetRestAxis(FVector::UpVector);
		Chip->SetMade(colony::loose::Kind::Wood);
		Chip->Throw(Out * Random.FRandRange(250.0f, 600.0f), FRotator(Random.FRandRange(-900.0f, 900.0f), Random.FRandRange(-900.0f, 900.0f), Random.FRandRange(-600.0f, 600.0f)),
			0.3f, false);
		Chip->SetLifeSpan(25.0f);
		WoodChips.Add(Chip);
	}
	WoodChips.RemoveAll([](const TWeakObjectPtr<AActor>& One) { return !One.IsValid(); });
	while (WoodChips.Num() > 120)
	{
		if (AActor* Old = WoodChips[0].Get())
		{
			Old->Destroy();
		}
		WoodChips.RemoveAt(0);
	}
}

void UFightSubsystem::SpawnBodyDecal(ASimPawnActor& Actor, const FVector& At, const FVector& Direction, float Amount)
{
	EnsureDecalMaterials();
	USkeletalMeshComponent* Mesh = Actor.GetDecalMesh();
	if (!WoundMaterial || !Mesh)
	{
		return;
	}
	const float Half = FMath::Clamp(5.0f + Amount * 0.5f, 6.0f, 12.0f);
	const FName Bone = Mesh->FindClosestBone(At);
	// The box straddles the body surface, its X axis along the bullet.
	UDecalComponent* Decal = UGameplayStatics::SpawnDecalAttached(WoundMaterial, FVector(14.0f, Half, Half), Mesh, Bone, At - Direction.GetSafeNormal() * 6.0f,
		Direction.Rotation(), EAttachLocation::KeepWorldPosition, 0.0f);
	if (Decal)
	{
		Decal->SetFadeScreenSize(0.0f);
		Decals.Add(Decal);
		++BodyDecals;
		TrimDecals();
	}
}

void UFightSubsystem::SpawnGroundDecal(const FVector& At, float RadiusCm)
{
	if (!PoolMaterial)
	{
		return;
	}
	// Straight down, a random turn so the blobs don't line up.
	UDecalComponent* Decal = UGameplayStatics::SpawnDecalAtLocation(GetWorld(), PoolMaterial, FVector(40.0f, RadiusCm, RadiusCm), At + FVector(Random.FRandRange(-20.0f, 20.0f), Random.FRandRange(-20.0f, 20.0f), 10.0f),
		FRotator(-90.0f, Random.FRandRange(0.0f, 360.0f), 0.0f), 0.0f);
	if (Decal)
	{
		Decal->SetFadeScreenSize(0.0f);
		Decals.Add(Decal);
		++GroundDecals;
		TrimDecals();
	}
}

int32 UFightSubsystem::GetLiveDecals() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<UDecalComponent>& Decal : Decals)
	{
		Count += Decal.IsValid() ? 1 : 0;
	}
	return Count;
}

// ---------------------------------------------------------------------------
// Per frame.

void UFightSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("fight");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	if (Bridge->GetSimGeneration() != LastGeneration)
	{
		LastGeneration = Bridge->GetSimGeneration();
		ResetEffects();
	}
	UpdatePlayerInput();
	UpdateLooseKicks(*Bridge);
	if (EffectsOn())
	{
		EnsureEffects();
		if (Holder && SolidMaterial)
		{
			const float GameDelta = DeltaTime * static_cast<float>(Bridge->GetSpeed());
			UpdateTracers(DeltaTime, GameDelta);
			UpdateParticles(GameDelta);
			UpdateCasings(GameDelta);
			UpdateTreeScars(DeltaTime);
			SyncPawns();
		}
	}
	HitMarkerSeconds = FMath::Max(0.0f, HitMarkerSeconds - Rim3DSlowTime::PlayerSeconds(GetWorld(), DeltaTime));
	FlushBlastNumbers();
	for (FFightDamageNumber& Number : DamageNumbers)
	{
		Number.Age += Rim3DSlowTime::PlayerSeconds(GetWorld(), DeltaTime);
	}
	DamageNumbers.RemoveAll([](const FFightDamageNumber& Number) { return Number.Age >= FightDamageNumberSeconds; });
	for (auto It = AlertFlash.CreateIterator(); It; ++It)
	{
		It.Value() += DeltaTime;
		if (It.Value() >= FightAlertFlashSeconds)
		{
			It.RemoveCurrent();
		}
	}
	EquipMessageSeconds = FMath::Max(0.0f, EquipMessageSeconds - Rim3DSlowTime::PlayerSeconds(GetWorld(), DeltaTime));
	DrawHitboxes();
	DrawThrowPath();
	DrawHud();
}

void UFightSubsystem::UpdateTracers(float DeltaTime, float GameDelta)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	TArray<FTransform> Transforms;
	Transforms.Reserve(Tracers.Num());
	TArray<FTransform> Beams;
	TArray<FTransform> BeamCores;
	TArray<FTransform> HotBeams;
	TArray<TArray<FTransform>> ByArrowModel;
	TArray<TPair<FVector, FLinearColor>> Glows;
	TArray<float> GlowStrengths;
	auto AddGlow = [&Glows, &GlowStrengths](const FFightTracer& T, const FVector& At, float Strength)
	{
		const FLinearColor Color = T.bPlasma ? FLinearColor(0.45f, 0.78f, 1.0f)
			: T.bLaser ? (T.bFriendly ? FLinearColor(0.25f, 1.0f, 0.35f) : FLinearColor(1.0f, 0.15f, 0.1f))
			: FLinearColor(1.0f, 0.68f, 0.32f);
		Glows.Emplace(At, Color);
		GlowStrengths.Add(Strength);
	};
	ByArrowModel.SetNum(ArrowModels.Num());
	const auto AddBeam = [&Beams, &BeamCores, &HotBeams](const FVector& From, const FVector& To, float WidthCm, bool bHot)
	{
		const FVector Line = To - From;
		const double Length = Line.Size();
		if (Length < 5.0 || WidthCm < 0.2f)
		{
			return;
		}
		const FQuat Along = FRotationMatrix::MakeFromZ(Line / Length).ToQuat();
		(bHot ? HotBeams : Beams).Add(FTransform(Along, From, FVector(WidthCm, WidthCm, Length / 100.0)));
		BeamCores.Add(FTransform(Along, From, FVector(WidthCm * 0.35f, WidthCm * 0.35f, Length / 100.0)));
	};

	for (int32 Index = Tracers.Num() - 1; Index >= 0; --Index)
	{
		FFightTracer& Tracer = Tracers[Index];
		// Game time, so a tracer frozen by the pause stays up however long the pause lasts.
		const float FlightDelta = Rim3DSlowTime::BodySeconds(GetWorld(), Tracer.Shooter, GameDelta);
		Tracer.Age += FlightDelta;

		// Share a lookup across the launch, arrow and streak paths. An impact may arrive before the first snapshot.
		const colony::ProjectileView* Found = nullptr;
		if (!Tracer.bDirKnown || !Tracer.bEnded)
		{
			const auto Match = std::lower_bound(Snapshot.projectiles.begin(), Snapshot.projectiles.end(), Tracer.Id,
				[](const colony::ProjectileView& ShotView, colony::Entity ShotId) { return ShotView.id < ShotId; });
			if (Match != Snapshot.projectiles.end() && Match->id == Tracer.Id)
			{
				Found = &*Match;
			}
		}
		if (!Tracer.bDirKnown)
		{
			// A rocket or a launcher's shell is drawn by UShooterFeelSubsystem (the rocket model, the shell), not as a streak; a magnet
			// fling (visual.payload) is the flung object itself, drawn by UpdateMagnetFx.
			if (Found && Found->def.valid() && Bridge->GetDefs()
				&& (Bridge->GetDefs()->get(Found->def).has("explosion") || Bridge->GetDefs()->get(Found->def).flag("visual.payload")))
			{
				Tracers.RemoveAtSwap(Index);
				continue;
			}
			if (Found && Found->def.valid() && Bridge->GetDefs())
			{
				Tracer.bLaser = Bridge->GetDefs()->get(Found->def).flag("visual.laser");
				Tracer.Model = Tracer.bLaser
					? FindLaserModel(Bridge->GetDefs()->get(Found->def).text("visual.mesh"), Tracer.bFriendly)
					: FindArrowModel(Bridge->GetDefs()->get(Found->def).text("visual.mesh"));
				Tracer.TipCm = static_cast<float>(Bridge->GetDefs()->get(Found->def).number("visual.tip", 0.3) * 100.0);
				Tracer.bStick = Bridge->GetDefs()->get(Found->def).flag("visual.stick", true);
				Tracer.LengthCm = static_cast<float>(Bridge->GetDefs()->get(Found->def).number("visual.length", 0.0) * 100.0);
				Tracer.BaseDamage = static_cast<float>(Bridge->GetDefs()->get(Found->def).number("projectile.damageAmountBase", 0.0));
				// A heavy thrown weapon's push (sneed 2026-12-07: the pila "is strong like 5 kg at that m/s"): its weight
				// (`projectile.massKg`) times the speed it flies at, kg m/s.
				Tracer.MomentumKgMs = static_cast<float>(Bridge->GetDefs()->get(Found->def).number("projectile.massKg", 0.0)) *
					FVector(Found->vx, Found->vy, Found->vz).Size();
				Tracer.LodgeChance = static_cast<float>(Bridge->GetDefs()->get(Found->def).number("visual.lodgeChance", 1.0));
				Tracer.LodgeSeconds = static_cast<float>(Bridge->GetDefs()->get(Found->def).number("visual.lodgeSeconds", 0.0));
				if (ArrowModels.IsValidIndex(Tracer.Model) && ArrowModels[Tracer.Model].Get() && ArrowModels[Tracer.Model].Get()->GetStaticMesh())
				{
					Tracer.ModelLengthCm = static_cast<float>(ArrowModels[Tracer.Model].Get()->GetStaticMesh()->GetBoundingBox().GetSize().X);
				}
			}
			if (Found)
			{
				const FVector Velocity(Found->vx, Found->vy, Found->vz);
				if (Velocity.SizeSquared() > 1.0e-8)
				{
					Tracer.Dir = Velocity.GetSafeNormal();
					Tracer.Speed = static_cast<float>(Velocity.Size() * 100.0 * colony::kStepsPerRealSecondAt1x);
					Tracer.bDirKnown = true;
				}
			}
			else if (Tracer.bEnded)
			{
				// Fired and stopped inside one step: it never showed in a snapshot.
				Tracer.bDirKnown = true;
			}
			else if (FlightDelta > 0.0f && ++Tracer.Frames > 6)
			{
				++TracersDropped;
				Tracers.RemoveAtSwap(Index);
				continue;
			}
		}
		if (!Tracer.bDirKnown)
		{
			continue;
		}

		// An arrow is drawn where the sim's projectile is (its arc under gravity, sneed 2026-12-03: "the arrow isn't even
		// shown as a projectile, it's an invisible hitscan"): between the last two steps, along its velocity.
		if (Tracer.Model >= 0 && !Tracer.bBeam && Tracer.bStick && !Tracer.bEnded)
		{
			const colony::ProjectileView* Flying = Found;
			if (Flying && ArrowModels.IsValidIndex(Tracer.Model))
			{
				const FVector Velocity(Flying->vx, Flying->vy, Flying->vz);
				const float Behind = 1.0f - Bridge->GetBlendAlpha();
				const FVector At = FightSimToWorldUnits(*Bridge, Flying->x - Flying->vx * Behind, Flying->y - Flying->vy * Behind, Flying->z - Flying->vz * Behind);
				const FVector Way = Velocity.GetSafeNormal().IsNearlyZero() ? Tracer.Dir : Velocity.GetSafeNormal();
				// Out of the bow first: from the nocked point until the sim's arrow is past it.
				if (!Tracer.bFollowed && FVector::DotProduct(At - Tracer.Start, Way) < 0.0)
				{
					Tracer.Distance += Tracer.Speed * FlightDelta;
					if (!ByArrowModel.IsValidIndex(Tracer.Model))
					{
						ByArrowModel.SetNum(ArrowModels.Num());
					}
					ByArrowModel[Tracer.Model].Add(FTransform(FRotationMatrix::MakeFromX(Way).ToQuat(), Tracer.Start + Way * (Tracer.Distance - Tracer.TipCm)));
					continue;
				}
				if (!Tracer.bFollowed)
				{
					// From the bow's own line onto the sim's (it leaves from the body's middle): eased over, not jumped.
					const FVector BowTip = Tracer.Start + Way * Tracer.Distance;
					Tracer.FollowOffset = BowTip - At;
					Tracer.FollowOffset -= Way * FVector::DotProduct(Tracer.FollowOffset, Way);
					if (Tracer.FollowOffset.Size() > 80.0)
					{
						Tracer.FollowOffset = FVector::ZeroVector;
					}
				}
				else
				{
					Tracer.FollowOffset *= FMath::Exp(-FightArrowSettleRate * FlightDelta);
				}
				Tracer.bFollowed = true;
				Tracer.Dir = Way;
				Tracer.LastAt = At + Tracer.FollowOffset;
				if (!ByArrowModel.IsValidIndex(Tracer.Model))
				{
					ByArrowModel.SetNum(ArrowModels.Num());
				}
				ByArrowModel[Tracer.Model].Add(FTransform(FRotationMatrix::MakeFromX(Way).ToQuat(), Tracer.LastAt - Way * Tracer.TipCm));
				continue;
			}
		}
		if (Tracer.bFollowed && Tracer.bEnded && !Tracer.bRebased)
		{
			// Its last stretch, from where it was last drawn to the hit.
			Tracer.bRebased = true;
			Tracer.Start = Tracer.LastAt;
			Tracer.Distance = 0.0f;
		}
		float ChordLength = TNumericLimits<float>::Max();
		if (Tracer.bEnded)
		{
			const FVector Chord = Tracer.End - Tracer.Start;
			ChordLength = static_cast<float>(Chord.Size());
			if (ChordLength > 1.0f)
			{
				Tracer.Dir = Chord / ChordLength;
			}
		}
		// A muzzle offset plus the launch velocity drew a parallel streak until it snapped to the impact.
		// Join the muzzle to the interpolated sim position instead, including drop. Never draw behind the muzzle.
		if (Found && !Tracer.bEnded && !Tracer.bStick)
		{
			const float Lag = 1.0f - Bridge->GetBlendAlpha();
			const FVector HeadAt = FightSimToWorldUnits(*Bridge, Found->x - Found->vx * Lag, Found->y - Found->vy * Lag, Found->z - Found->vz * Lag);
			const FVector Ray = HeadAt - Tracer.Start;
			if (FVector::DotProduct(Ray, FVector(Found->vx, Found->vy, Found->vz)) <= 0.0 || Ray.SizeSquared() < 1.0)
			{
				continue;
			}
			Tracer.Dir = Ray.GetSafeNormal();
			Tracer.Distance = static_cast<float>(Ray.Size());
		}
		else
		{
			Tracer.Distance += Tracer.Speed * FlightDelta;
		}

		if (Tracer.bBeam && Tracer.BeamLinger >= 0.0f)
		{
			// Landed: the whole line glows on and thins away.
			Tracer.BeamLinger -= FlightDelta;
			if (Tracer.BeamLinger <= 0.0f)
			{
				Tracers.RemoveAtSwap(Index);
				continue;
			}
			AddBeam(Tracer.Start, Tracer.End, Tracer.BeamWidthCm * (Tracer.BeamLinger / FightBeamLingerSeconds), Tracer.bHotBeam);
			continue;
		}
		if (Tracer.bBeam && Tracer.bEnded && Tracer.Distance >= ChordLength)
		{
			++TracersArrived;
			SpawnImpact(Tracer);
			Tracer.BeamLinger = FightBeamLingerSeconds;
			AddBeam(Tracer.Start, Tracer.End, Tracer.BeamWidthCm, Tracer.bHotBeam);
			continue;
		}
		if (Tracer.ArrivedShow >= 0.0f || (Tracer.bEnded && Tracer.Distance >= ChordLength && Tracer.Model >= 0 && !Tracer.bStick &&
			ArrowModels.IsValidIndex(Tracer.Model) && Tracer.Age < FightTracerMinShowSeconds))
		{
			// A bullet that landed too soon to be seen: its streak stays, ending on the hit, for the rest of the minimum.
			if (Tracer.ArrivedShow < 0.0f)
			{
				++TracersArrived;
				Tracer.ArrivedShow = FightTracerMinShowSeconds - Tracer.Age;
				SpawnImpact(Tracer);
			}
			Tracer.ArrivedShow -= FlightDelta;
			if (Tracer.ArrivedShow <= 0.0f || !ArrowModels.IsValidIndex(Tracer.Model))
			{
				Tracers.RemoveAtSwap(Index);
				continue;
			}
			if (!ByArrowModel.IsValidIndex(Tracer.Model))
			{
				ByArrowModel.SetNum(ArrowModels.Num());
			}
			const float Streak = FMath::Min(ChordLength, FMath::Max(FightTracerMinStreakCm, Tracer.Speed * FightTracerStreakSeconds));
			const float Squeeze = Tracer.LengthCm > 1.0f ? FMath::Max(0.05f, Streak / Tracer.LengthCm) : 1.0f;
			ByArrowModel[Tracer.Model].Add(FTransform(FRotationMatrix::MakeFromX(Tracer.Dir).ToQuat(), Tracer.Start + Tracer.Dir * (ChordLength - Tracer.TipCm),
				FVector(Squeeze, 1.0f, 1.0f)));
			AddGlow(Tracer, Tracer.End, Tracer.bLaser || Tracer.bPlasma ? FightTracerLightLaser : FightTracerLightBullet);
			continue;
		}
		if (Tracer.bEnded && Tracer.Distance >= ChordLength)
		{
			++TracersArrived;
			// An arrow or pila that missed the bodies stays stuck where it landed, its point a little way in.
			if (Tracer.Model >= 0 && Tracer.bStick && Tracer.HitKind != colony::ProjectileHitKind::Pawn && Tracer.HitKind != colony::ProjectileHitKind::Armor)
			{
				StickOrLooseArrow(Tracer);
			}
			if (Tracer.Model >= 0 && Tracer.bStick && (Tracer.HitKind == colony::ProjectileHitKind::Pawn || Tracer.HitKind == colony::ProjectileHitKind::Armor))
			{
				// The pila lodges half the time (sneed 2026-12-04, visual.lodgeChance); the rest glance off and fall.
				if (Tracer.LodgeChance >= 0.999f || FMath::FRand() < Tracer.LodgeChance)
				{
					LodgeArrow(Tracer);
				}
				else
				{
					DropGlancedArrow(Tracer);
				}
			}
			const FFightTracer Done = Tracer;
			Tracers.RemoveAtSwap(Index);
			SpawnImpact(Done);
			continue;
		}
		if (Tracer.Age > FightTracerMaxAge || Tracer.Distance > FightTracerMaxDistance)
		{
			++TracersDropped;
			Tracers.RemoveAtSwap(Index);
			continue;
		}

		if (Tracer.bBeam)
		{
			AddBeam(Tracer.Start, Tracer.Start + Tracer.Dir * FMath::Min(Tracer.Distance, ChordLength), Tracer.BeamWidthCm, Tracer.bHotBeam);
			FFightTracer Lit = Tracer;
			Lit.bPlasma = !Tracer.bLaser;
			AddGlow(Lit, Tracer.Start + Tracer.Dir * FMath::Min(Tracer.Distance, ChordLength) * 0.5f, FightTracerLightBeam);
			continue;
		}
		if (Tracer.Model >= 0 && ArrowModels.IsValidIndex(Tracer.Model))
		{
			// The model's origin is its centre of mass, TipCm behind the point (the briefs' convention).
			const float Head = FMath::Min(Tracer.Distance, ChordLength) - Tracer.TipCm;
			if (!ByArrowModel.IsValidIndex(Tracer.Model))
			{
				ByArrowModel.SetNum(ArrowModels.Num());
			}
			// A bullet's streak is as long as it flies in FightTracerStreakSeconds of game time (so it reads at any speed),
			// squeezed into the distance flown so far (it starts at the muzzle, not behind it).
			float Squeeze = 1.0f;
			if (Tracer.LengthCm > 1.0f)
			{
				const float GameRate = DeltaTime > 0.0f ? GameDelta / DeltaTime : 0.0f;
				const float Streak = FMath::Clamp(Tracer.Speed * FightTracerStreakSeconds * GameRate, Tracer.LengthCm, FightTracerStreakMaxCm);
				Squeeze = FMath::Clamp(FMath::Min(FMath::Min(Tracer.Distance, ChordLength), Streak) / Tracer.LengthCm, 0.05f, Streak / Tracer.LengthCm);
			}
			ByArrowModel[Tracer.Model].Add(FTransform(FRotationMatrix::MakeFromX(Tracer.Dir).ToQuat(), Tracer.Start + Tracer.Dir * Head, FVector(Squeeze, 1.0f, 1.0f)));
			if (!Tracer.bStick)  // a bullet or bolt model, not an arrow or pila
			{
				AddGlow(Tracer, Tracer.Start + Tracer.Dir * Head, Tracer.bLaser || Tracer.bPlasma ? FightTracerLightLaser : FightTracerLightBullet);
			}
			continue;
		}
		// (one that hangs in stopped time is drawn as long as it flew)
		const float Length = FMath::Clamp(Tracer.Speed * Rim3DSlowTime::PlayerSeconds(GetWorld(), FlightDelta) * 1.5f, 150.0f, 1800.0f);
		const float TailDistance = FMath::Max(0.0f, Tracer.Distance - Length);
		const float Segment = Tracer.Distance - TailDistance;
		if (Segment > 20.0f)
		{
			Transforms.Add(FTransform(FRotationMatrix::MakeFromZ(Tracer.Dir).ToQuat(), Tracer.Start + Tracer.Dir * TailDistance, FVector(1.0, 1.0, Segment / 100.0f)));
			AddGlow(Tracer, Tracer.Start + Tracer.Dir * Tracer.Distance, Tracer.bPlasma ? FightTracerLightLaser : FightTracerLightBullet);
		}
	}
	UpdateTracerLights(Glows, GlowStrengths);

	if (TracerInstances)
	{
		TracerInstances->ClearInstances();
		if (!Transforms.IsEmpty())
		{
			TracerInstances->AddInstances(Transforms, false, true);
		}
	}
	// Arrows in flight and stuck ones (a model loaded after a tracer took its index is in ByArrowModel already sized).
	ByArrowModel.SetNum(ArrowModels.Num());
	for (int32 Index = StuckArrows.Num() - 1; Index >= 0; --Index)
	{
		FStuckArrow& Stuck = StuckArrows[Index];
		Stuck.Age += GameDelta;
		if (Stuck.Age >= FightStuckArrowSeconds || !ByArrowModel.IsValidIndex(Stuck.Model))
		{
			StuckArrows.RemoveAt(Index);
			continue;
		}
		ByArrowModel[Stuck.Model].Add(Stuck.At);
	}
	UpdateLodgedArrows(GameDelta, ByArrowModel);
	ArrowsDrawn = 0;
	for (int32 Index = 0; Index < ArrowModels.Num(); ++Index)
	{
		UInstancedStaticMeshComponent* ArrowModel = ArrowModels[Index].Get();
		if (!ArrowModel || (ArrowModel->GetInstanceCount() == 0 && ByArrowModel[Index].IsEmpty()))
		{
			continue;
		}
		ArrowModel->ClearInstances();
		if (!ByArrowModel[Index].IsEmpty())
		{
			ArrowModel->AddInstances(ByArrowModel[Index], false, true);
			ArrowsDrawn += ByArrowModel[Index].Num();
		}
	}
	UpdateChargeFx(DeltaTime, Beams, BeamCores);
	UpdateMagnetFx(DeltaTime, Beams, BeamCores);
	if (BeamInstances && BeamCoreInstances)
	{
		BeamInstances->ClearInstances();
		BeamCoreInstances->ClearInstances();
		if (!Beams.IsEmpty())
		{
			BeamInstances->AddInstances(Beams, false, true);
		}
		if (HotBeamInstances)
		{
			HotBeamInstances->ClearInstances();
			if (!HotBeams.IsEmpty())
			{
				HotBeamInstances->AddInstances(HotBeams, false, true);
			}
		}
		if (!BeamCores.IsEmpty())
		{
			BeamCoreInstances->AddInstances(BeamCores, false, true);
		}
	}
}

void UFightSubsystem::UpdateChargeFx(float DeltaTime, TArray<FTransform>& Beams, TArray<FTransform>& BeamCores)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	UStaticMeshComponent* Gun = nullptr;
	const colony::Def* Def = nullptr;
	if (Bridge && Bridge->GetDefs() && Protagonist && Protagonist->IsDirectMode())
	{
		const colony::ThingView* Me = Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled());
		if (Me && Me->weapon.valid() && Bridge->GetDefs()->get(Me->weapon).has("visual.chargeFx"))
		{
			Def = &Bridge->GetDefs()->get(Me->weapon);
			Gun = GetHeldGun(Me->id);
		}
	}
	// How charged it looks: up with the held trigger, a quick fade after the shot (or on letting go of the gun).
	const float MaxSeconds = Def ? FMath::Max(0.1f, static_cast<float>(Def->number("charge.maxSeconds", 1.2))) : 1.0f;
	const float Wanted = Def && ChargeHeld >= 0.0f ? FMath::Clamp(ChargeHeld / MaxSeconds, 0.0f, 1.0f) : 0.0f;
	ChargeLook = Wanted >= ChargeLook ? Wanted : FMath::Max(Wanted, ChargeLook - DeltaTime / 0.35f);
	if (Gun != ChargeGun.Get())
	{
		// Another gun (or none): the last one's glow back to normal and its light off.
		for (int32 i = 0; i < ChargeMids.Num(); ++i)
		{
			if (UMaterialInstanceDynamic* Mid = ChargeMids[i].Get())
			{
				Mid->SetScalarParameterValue(TEXT("EmissiveStrength"), ChargeMidBase[i]);
			}
		}
		if (UPointLightComponent* Old = ChargeLight.Get())
		{
			Old->DestroyComponent();
		}
		ChargeMids.Reset();
		ChargeMidBase.Reset();
		ChargeLight = nullptr;
		ChargeGun = Gun;
		if (Gun && Gun->GetStaticMesh())
		{
			for (int32 Slot = 0; Slot < Gun->GetNumMaterials(); ++Slot)
			{
				UMaterialInstanceDynamic* Mid = Gun->CreateDynamicMaterialInstance(Slot);
				float Base = 1.0f;
				if (Mid)
				{
					Mid->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("EmissiveStrength")), Base);
				}
				ChargeMids.Add(Mid);
				ChargeMidBase.Add(Base);
			}
			const FBox Box = Gun->GetStaticMesh()->GetBoundingBox();
			UPointLightComponent* Light = NewObject<UPointLightComponent>(Gun->GetOwner());
			Light->SetupAttachment(Gun);
			Light->SetRelativeLocation(FVector(FMath::Lerp(Box.Min.X, Box.Max.X, 0.55), 0.0, Box.Max.Z + 2.0));
			Light->SetIntensityUnits(ELightUnits::Candelas);
			Light->SetIntensity(0.0f);
			Light->SetAttenuationRadius(static_cast<float>(Def->number("visual.chargeFx.radius", 4.0)) * 100.0f);
			Light->SetLightColor(VisualMesh::ReadColor(*Def, "visual.chargeFx.color", FLinearColor(0.45f, 0.78f, 1.0f)));
			Light->SetSourceRadius(3.0f);
			Light->SetCastShadows(false);  // no lag
			Light->bAffectTranslucentLighting = false;
			Light->SetVisibility(false);
			Light->RegisterComponent();
			ChargeLight = Light;
		}
	}
	if (!Gun || !Def || !Gun->GetStaticMesh())
	{
		return;
	}
	const float Look = ChargeLook;
	const float Now = GetWorld()->GetTimeSeconds();
	// An unstable charge: a quick uneven flicker, harder near full.
	const float Flicker = 1.0f + (0.08f + 0.12f * Look) * FMath::Sin(Now * 37.0f) + 0.07f * FMath::Sin(Now * 91.0f + 0.7f);
	const float CellsGlow = static_cast<float>(Def->number("visual.chargeFx.cellsGlow", 8.0));
	for (int32 i = 0; i < ChargeMids.Num(); ++i)
	{
		if (UMaterialInstanceDynamic* Mid = ChargeMids[i].Get())
		{
			Mid->SetScalarParameterValue(TEXT("EmissiveStrength"), ChargeMidBase[i] * (1.0f + CellsGlow * Look * Look * Flicker));
		}
	}
	if (UPointLightComponent* Light = ChargeLight.Get())
	{
		const bool bLit = Look > 0.01f && Gun->IsVisible();
		Light->SetVisibility(bLit);
		if (bLit)
		{
			Light->SetIntensity(static_cast<float>(Def->number("visual.chargeFx.candela", 60.0)) * FMath::Pow(Look, 1.5f) * Flicker);
		}
	}
	if (Look <= 0.02f || !Gun->IsVisible())
	{
		return;
	}
	++ChargeFxFrames;
	// Arcs: jagged lightning along the cells on top of the gun (from its model's box: the back third to the front fifth,
	// just under the top), more and brighter as it charges, new every frame; at full charge a few crackle off the muzzle.
	const FBox Box = Gun->GetStaticMesh()->GetBoundingBox();
	const FTransform Frame = Gun->GetComponentTransform();
	const float Len = Box.Max.X - Box.Min.X;
	const float Top = Box.Max.Z - 0.12f * (Box.Max.Z - Box.Min.Z);
	const FVector RailFrom(Box.Min.X + 0.35f * Len, 0.0, Top);
	const FVector RailTo(Box.Min.X + 0.82f * Len, 0.0, Top);
	const auto AddArc = [&Beams, &BeamCores, &Frame](const FVector& LocalFrom, const FVector& LocalTo, float Wiggle, float WidthCm, int32 Pieces)
	{
		FVector Last = Frame.TransformPosition(LocalFrom);
		for (int32 k = 1; k <= Pieces; ++k)
		{
			const float T = static_cast<float>(k) / static_cast<float>(Pieces);
			FVector Local = FMath::Lerp(LocalFrom, LocalTo, T);
			if (k < Pieces)
			{
				Local += FVector(FMath::FRandRange(-0.3f, 0.3f) * Wiggle, FMath::FRandRange(-1.0f, 1.0f) * Wiggle, FMath::FRandRange(-0.6f, 1.0f) * Wiggle);
			}
			const FVector Next = Frame.TransformPosition(Local);
			const FVector Line = Next - Last;
			const double Length = Line.Size();
			if (Length > 0.2)
			{
				const FQuat Along = FRotationMatrix::MakeFromZ(Line / Length).ToQuat();
				Beams.Add(FTransform(Along, Last, FVector(WidthCm, WidthCm, Length / 100.0)));
				BeamCores.Add(FTransform(Along, Last, FVector(WidthCm * 0.35f, WidthCm * 0.35f, Length / 100.0)));
			}
			Last = Next;
		}
	};
	const int32 Arcs = 1 + FMath::FloorToInt32(4.0f * Look);
	for (int32 a = 0; a < Arcs; ++a)
	{
		if (FMath::FRand() > 0.35f + 0.65f * Look)
		{
			continue;  // low charge: arcs come and go
		}
		const float From = FMath::FRandRange(0.0f, 0.6f);
		const float To = FMath::Min(1.0f, From + FMath::FRandRange(0.25f, 0.6f));
		const float Side = FMath::FRandRange(-2.5f, 2.5f);
		AddArc(FMath::Lerp(RailFrom, RailTo, From) + FVector(0.0, Side, 0.0), FMath::Lerp(RailFrom, RailTo, To) + FVector(0.0, -Side, 0.0),
			1.2f + 1.8f * Look, 0.25f + 0.45f * Look, 7);
	}
	if (Look >= 0.999f)
	{
		const FVector Muzzle(Box.Max.X, 0.0, (Box.Min.Z + Box.Max.Z) * 0.5f);
		for (int32 a = 0; a < 3; ++a)
		{
			const FVector Out = Muzzle + FVector(FMath::FRandRange(3.0f, 9.0f), FMath::FRandRange(-6.0f, 6.0f), FMath::FRandRange(-5.0f, 6.0f));
			AddArc(Muzzle, Out, 1.5f, 0.3f, 4);
		}
	}
}

UStaticMeshComponent* UFightSubsystem::MagnetPiece(int32 Index, UStaticMesh* Mesh)
{
	while (MagnetPieces.Num() <= Index)
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(Holder);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetCanEverAffectNavigation(false);
		Piece->SetCastShadow(true);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetupAttachment(Holder->GetRootComponent());
		Piece->RegisterComponent();
		MagnetPieces.Add(Piece);
	}
	UStaticMeshComponent* Piece = MagnetPieces[Index];
	if (Piece->GetStaticMesh() != Mesh)
	{
		Piece->SetStaticMesh(Mesh);
	}
	Piece->SetVisibility(true);
	return Piece;
}

void UFightSubsystem::UpdateMagnetFx(float DeltaTime, TArray<FTransform>& Beams, TArray<FTransform>& BeamCores)
{
	MagnetHeldDrawn = 0;
	MagnetFlungDrawn = 0;
	const USimSubsystem* Bridge = BridgeSource.Get();
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	int32 Used = 0;
	int32 LightsUsed = 0;
	if (Bridge && Bridge->GetDefs() && Buildings && Holder)
	{
		const colony::Snapshot& Now = Bridge->GetCurrentSnapshot();
		const colony::Snapshot& Before = Bridge->GetPreviousSnapshot();
		const float Alpha = Bridge->GetSpeed() > 0 ? Bridge->GetBlendAlpha() : 1.0f;
		const float Time = GetWorld()->GetTimeSeconds();
		const auto AddWorldArc = [&Beams, &BeamCores](const FVector& From, const FVector& To, float Wiggle, float WidthCm, int32 Bits)
		{
			FVector Last = From;
			for (int32 k = 1; k <= Bits; ++k)
			{
				FVector Next = FMath::Lerp(From, To, static_cast<float>(k) / static_cast<float>(Bits));
				if (k < Bits)
				{
					Next += FMath::VRand() * FMath::FRandRange(0.3f, 1.0f) * Wiggle;
				}
				const FVector Line = Next - Last;
				const double Length = Line.Size();
				if (Length > 0.2)
				{
					const FQuat Along = FRotationMatrix::MakeFromZ(Line / Length).ToQuat();
					Beams.Add(FTransform(Along, Last, FVector(WidthCm, WidthCm, Length / 100.0)));
					BeamCores.Add(FTransform(Along, Last, FVector(WidthCm * 0.35f, WidthCm * 0.35f, Length / 100.0)));
				}
				Last = Next;
			}
		};
		// Held: floats a hand's length past the palms, bobbing and slowly turning, held by crackling arcs.
		for (const colony::ThingView& View : Now.things)
		{
			if (!View.magnetHeld.valid())
			{
				continue;
			}
			UStaticMeshComponent* Gun = GetHeldGun(View.id);
			UStaticMesh* Mesh = Buildings->GetItemMesh(View.magnetHeld);
			if (!Gun || !Gun->IsVisible() || !Gun->GetStaticMesh() || !Mesh)
			{
				continue;
			}
			const FBox Box = Gun->GetStaticMesh()->GetBoundingBox();
			const FTransform Frame = Gun->GetComponentTransform();
			const float Phase = static_cast<float>((entt::to_integral(View.id) % 97)) * 0.37f;
			const FVector MidLocal((Box.Max.X + 38.0f), (Box.Min.Y + Box.Max.Y) * 0.5f, (Box.Min.Z + Box.Max.Z) * 0.5f + 4.0f * FMath::Sin(Time * 2.3f + Phase));
			const FVector Mid = Frame.TransformPosition(MidLocal);
			// Heavier things sit lower and turn slower.
			const float Kg = FMath::Clamp(View.magnetHeldKg, 5.0f, 100.0f);
			const float Spin = 40.0f / FMath::Sqrt(Kg);
			const FBox MeshBox = Mesh->GetBoundingBox();
			const float Size = FMath::Max(1.0f, static_cast<float>(MeshBox.GetSize().GetMax()));
			const float Scale = FMath::Clamp(45.0f / Size, 0.3f, 1.5f);
			const FQuat Turn = Frame.GetRotation() * FQuat(FRotator(8.0f * FMath::Sin(Time * 1.7f + Phase), Time * Spin * 6.0f, 6.0f * FMath::Cos(Time * 1.3f)));
			UStaticMeshComponent* Piece = MagnetPiece(Used++, Mesh);
			Piece->SetWorldTransform(FTransform(Turn, Mid - Turn.RotateVector(MeshBox.GetCenter() * Scale), FVector(Scale)));
			++MagnetHeldDrawn;
			// Arcs from both emitters (the front of each gauntlet) to the object, and a few licking around it.
			const float Front = Box.Max.X - 2.0f;
			const float MidZ = (Box.Min.Z + Box.Max.Z) * 0.5f;
			const FVector Emit[2] = {Frame.TransformPosition(FVector(Front, FMath::Lerp(Box.Min.Y, Box.Max.Y, 0.15f), MidZ)),
				Frame.TransformPosition(FVector(Front, FMath::Lerp(Box.Min.Y, Box.Max.Y, 0.85f), MidZ))};
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const int32 Arcs = 1 + (FMath::FRand() < 0.6f ? 1 : 0);
				for (int32 a = 0; a < Arcs; ++a)
				{
					const FVector To = Mid + FMath::VRand() * Size * Scale * 0.35f;
					AddWorldArc(Emit[Side], To, 3.5f, FMath::FRandRange(0.2f, 0.5f), 8);
				}
			}
			if (FMath::FRand() < 0.5f)
			{
				const FVector A = Mid + FMath::VRand() * Size * Scale * 0.55f;
				AddWorldArc(A, Mid + FMath::VRand() * Size * Scale * 0.55f, 2.0f, 0.25f, 5);
			}
			if (LightsUsed < 4)
			{
				while (MagnetLights.Num() <= LightsUsed)
				{
					UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
					Light->SetupAttachment(Holder->GetRootComponent());
					Light->SetIntensityUnits(ELightUnits::Candelas);
					Light->SetAttenuationRadius(350.0f);
					Light->SetLightColor(FLinearColor(0.45f, 0.8f, 1.0f));
					Light->SetSourceRadius(4.0f);
					Light->SetCastShadows(false);
					Light->bAffectTranslucentLighting = false;
					Light->RegisterComponent();
					MagnetLights.Add(Light);
				}
				UPointLightComponent* Light = MagnetLights[LightsUsed++];
				Light->SetWorldLocation(Mid);
				Light->SetIntensity(35.0f * (0.75f + 0.25f * FMath::Sin(Time * 41.0f) + 0.15f * FMath::FRand()));
				Light->SetVisibility(true);
			}
		}
		// Flung: the object itself where the sim's projectile is, tumbling end over end (faster when lighter).
		for (const colony::ProjectileView& View : Now.projectiles)
		{
			if (!View.payload.valid())
			{
				continue;
			}
			UStaticMesh* Mesh = Buildings->GetItemMesh(View.payload);
			if (!Mesh)
			{
				continue;
			}
			FVector At = FightSimToWorldUnits(*Bridge, View.x, View.y, View.z);
			for (const colony::ProjectileView& Old : Before.projectiles)
			{
				if (Old.id == View.id)
				{
					At = FMath::Lerp(FightSimToWorldUnits(*Bridge, Old.x, Old.y, Old.z), At, Alpha);
					break;
				}
			}
			const FVector Dir = FVector(View.vx, View.vy, View.vz).GetSafeNormal();
			const float Kg = FMath::Clamp(View.payloadKg, 5.0f, 100.0f);
			const FBox MeshBox = Mesh->GetBoundingBox();
			const float Size = FMath::Max(1.0f, static_cast<float>(MeshBox.GetSize().GetMax()));
			const float Scale = FMath::Clamp(45.0f / Size, 0.3f, 1.5f);
			const float Phase = static_cast<float>((entt::to_integral(View.id) % 89)) * 0.53f;
			const FQuat Heading = Dir.IsNearlyZero() ? FQuat::Identity : FRotationMatrix::MakeFromX(Dir).ToQuat();
			const FQuat Turn = Heading * FQuat(FRotator(-(Time * 900.0f / FMath::Sqrt(Kg)) + Phase * 57.0f, 0.0f, Phase * 33.0f));
			UStaticMeshComponent* Piece = MagnetPiece(Used++, Mesh);
			Piece->SetWorldTransform(FTransform(Turn, At - Turn.RotateVector(MeshBox.GetCenter() * Scale), FVector(Scale)));
			++MagnetFlungDrawn;
			// A last flicker of charge clinging to it.
			if (FMath::FRand() < 0.4f)
			{
				AddWorldArc(At + FMath::VRand() * Size * Scale * 0.5f, At + FMath::VRand() * Size * Scale * 0.5f, 2.0f, 0.2f, 4);
			}
		}
	}
	for (int32 i = Used; i < MagnetPieces.Num(); ++i)
	{
		if (MagnetPieces[i] && MagnetPieces[i]->IsVisible())
		{
			MagnetPieces[i]->SetVisibility(false);
		}
	}
	for (int32 i = LightsUsed; i < MagnetLights.Num(); ++i)
	{
		if (MagnetLights[i] && MagnetLights[i]->IsVisible())
		{
			MagnetLights[i]->SetVisibility(false);
		}
	}
}

void UFightSubsystem::UpdateParticles(float GameDelta)
{
	TArray<TArray<FTransform>> ByKind;
	ByKind.SetNum(static_cast<int32>(EFightParticle::Count));
	for (int32 Index = Particles.Num() - 1; Index >= 0; --Index)
	{
		FParticle& Particle = Particles[Index];
		const float PieceDelta = Rim3DSlowTime::EffectSeconds(GetWorld(), Particle.Age, GameDelta);
		Particle.Age += PieceDelta;
		if (Particle.Age >= Particle.Life)
		{
			Particles.RemoveAtSwap(Index);
			continue;
		}
		Particle.Velocity.Z -= Particle.Gravity * PieceDelta;
		Particle.Velocity *= FMath::Max(0.0f, 1.0f - Particle.Drag * PieceDelta);
		Particle.Position += Particle.Velocity * PieceDelta;
		const float T = Particle.Age / Particle.Life;
		float Scale = Particle.SizeCm / 10.0f;
		if (Particle.Kind == EFightParticle::Flash)
		{
			Scale *= 1.0f - T * 0.7f;
		}
		else if (Particle.Kind == EFightParticle::Smoke)
		{
			Scale *= (0.5f + T * 0.8f) * (T > 0.6f ? (1.0f - T) / 0.4f : 1.0f);
		}
		else if (T > 0.7f)
		{
			Scale *= (1.0f - T) / 0.3f;
		}
		if (Particle.Kind == EFightParticle::Blood)
		{
			// The drop mesh is long along Z: point it along the velocity and stretch it with speed (a streak in flight,
			// round once it slows).
			const float Speed = Particle.Velocity.Size();
			const FRotator Along = Speed > 1.0f ? FRotationMatrix::MakeFromZ(Particle.Velocity / Speed).Rotator() : FRotator::ZeroRotator;
			const float Stretch = 0.6f + FMath::Min(Speed / 250.0f, 1.6f);
			ByKind[static_cast<int32>(Particle.Kind)].Add(FTransform(Along, Particle.Position, FVector(Scale, Scale, Scale * Stretch)));
			continue;
		}
		ByKind[static_cast<int32>(Particle.Kind)].Add(FTransform(FRotator(T * 400.0f, T * 700.0f, 0.0f), Particle.Position, FVector(Scale)));
	}
	for (int32 Kind = 0; Kind < ByKind.Num(); ++Kind)
	{
		if (UInstancedStaticMeshComponent* Component = ParticleInstances.IsValidIndex(Kind) ? ParticleInstances[Kind].Get() : nullptr)
		{
			if (Component->GetInstanceCount() > 0 || !ByKind[Kind].IsEmpty())
			{
				Component->ClearInstances();
				if (!ByKind[Kind].IsEmpty())
				{
					Component->AddInstances(ByKind[Kind], false, true);
				}
			}
		}
	}
}

void UFightSubsystem::EjectCasing(const colony::Event& Event)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetDefs() || !Event.def.valid() || CasingInstances.Num() < 3)
	{
		return;
	}
	// Which case, by the gun: none for bows, charge guns, launchers and the like.
	const FString Name = UTF8_TO_TCHAR(Bridge->GetDefs()->get(Event.def).defName().c_str());
	for (const TCHAR* None : {TEXT("Bow"), TEXT("Charge"), TEXT("Launcher"), TEXT("Pila"), TEXT("Mortar"), TEXT("Rocket"), TEXT("Foam"),
			 TEXT("Grenade"), TEXT("Doomsday"), TEXT("Inferno"), TEXT("EMP"), TEXT("Smoke")})
	{
		if (Name.Contains(None))
		{
			return;
		}
	}
	const int32 Kind = Name.Contains(TEXT("Shotgun")) ? 2 : (Name.Contains(TEXT("Pistol")) || Name.Contains(TEXT("Revolver"))) ? 1 : 0;
	// The gun's frame (+X out of the barrel, +Y right, +Z up) and its ejection port in it.
	FTransform Frame;
	FVector Port;
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const bool bMe = Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() == Event.thing;
	bool bFound = false;
	if (bMe && Protagonist->GetBody() && Protagonist->GetBody()->IsFirstPerson())
	{
		FVector Muzzle;
		if (const UGunRangeSubsystem* Range = GetWorld()->GetSubsystem<UGunRangeSubsystem>(); Range && Range->GetViewGunFrame(Frame, Muzzle))
		{
			// Above the grip a little towards the barrel, on the right side: where a bolt or a breech opens.
			Port = FVector(Muzzle.X * 0.12f + 6.0f, 1.5f, Muzzle.Z);
			bFound = true;
		}
	}
	if (!bFound)
	{
		const UStaticMeshComponent* Gun = GetHeldGun(Event.thing);
		if (!Gun || !Gun->IsVisible() || !Gun->GetStaticMesh())
		{
			return;
		}
		const FBox Box = Gun->GetStaticMesh()->GetBoundingBox();
		Frame = Gun->GetComponentTransform();
		Frame.SetScale3D(FVector::OneVector);
		Port = Gun->GetComponentTransform().GetScale3D() * FVector(Box.Min.X + 0.42 * (Box.Max.X - Box.Min.X), Box.Max.Y,
			0.5 * (Box.Min.Z + Box.Max.Z) + 0.25 * (Box.Max.Z - Box.Min.Z));
	}
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	const FVector At = Frame.TransformPosition(Port);
	if (!Controller || !Controller->PlayerCameraManager || FVector::Dist(At, Controller->PlayerCameraManager->GetCameraLocation()) > 2500.0)
	{
		return;
	}
	if (Casings.Num() >= 80)
	{
		Casings.RemoveAt(0);  // the oldest goes
	}
	FCasing& Case = Casings.AddDefaulted_GetRef();
	Case.Kind = Kind;
	Case.Position = At;
	// Out to the right and up, a little back, each a bit different.
	const FVector Out(Random.FRandRange(-60.0f, -10.0f), Random.FRandRange(180.0f, 260.0f), Random.FRandRange(120.0f, 200.0f));
	Case.Velocity = Frame.TransformVectorNoScale(Out);
	// Lying across the barrel at first (its length along the gun's right), spinning end over end.
	Case.Rotation = Frame.GetRotation() * FQuat(FVector::UpVector, FMath::DegreesToRadians(90.0f + Random.FRandRange(-20.0f, 20.0f)));
	Case.Spin = FVector(Random.FRandRange(-200.0f, 200.0f), Random.FRandRange(900.0f, 1600.0f), Random.FRandRange(-400.0f, 400.0f));
	++CasingsEjected;
}

void UFightSubsystem::UpdateCasings(float GameDelta)
{
	constexpr float Life = 30.0f;  // seconds a case lies about
	const USimSubsystem* Bridge = BridgeSource.Get();
	TArray<FTransform> ByKind[3];
	for (int32 Index = Casings.Num() - 1; Index >= 0; --Index)
	{
		FCasing& Case = Casings[Index];
		const float CaseDelta = Rim3DSlowTime::EffectSeconds(GetWorld(), Case.Age, GameDelta);
		Case.Age += CaseDelta;
		if (Case.Age >= Life)
		{
			Casings.RemoveAt(Index);
			continue;
		}
		// Half the case's thickness, so it lies on the ground (the models are real size, the boxes a little smaller).
		const float Radius = bCasingModels ? (Case.Kind == 2 ? 1.0f : Case.Kind == 1 ? 0.5f : 0.6f) : (Case.Kind == 2 ? 0.95f : 0.45f);
		if (!Case.bRest && Bridge && CaseDelta > 0.0f)
		{
			const float Step = FMath::Min(CaseDelta, 0.05f);
			Case.Velocity.Z -= 980.0f * Step;
			Case.Position += Case.Velocity * Step;
			Case.Rotation = (Case.Rotation * FQuat::MakeFromEuler(Case.Spin * Step)).GetNormalized();
			const FVector Here = (Case.Position - Bridge->GetWorldOrigin()) / 100.0;
			const float Floor = static_cast<float>(Bridge->SimToWorld(static_cast<float>(Here.X), static_cast<float>(Here.Y), 0).Z) + Radius;
			if (Case.Position.Z <= Floor)
			{
				Case.Position.Z = Floor;
				if (Case.Velocity.Z < 0.0f)
				{
					Case.Velocity.Z = -Case.Velocity.Z * 0.35f;  // a light, hard case bounces and skitters
				}
				Case.Velocity.X *= 0.6f;
				Case.Velocity.Y *= 0.6f;
				Case.Spin *= 0.55f;
				// Brought down to lie on its side (its length along the ground).
				const FVector Length = Case.Rotation.GetAxisX();
				const FVector Flat = FVector(Length.X, Length.Y, 0.0).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
				Case.Rotation = (FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Length, Flat), 0.5f) * Case.Rotation).GetNormalized();
				if (Case.Velocity.Size() < 20.0f)
				{
					Case.bRest = true;
					Case.Velocity = FVector::ZeroVector;
				}
			}
		}
		const float Shrink = Case.Age > Life - 2.0f ? (Life - Case.Age) / 2.0f : 1.0f;
		ByKind[FMath::Clamp(Case.Kind, 0, 2)].Add(FTransform(Case.Rotation, Case.Position, FVector(Shrink)));
	}
	for (int32 Kind = 0; Kind < 3 && Kind < CasingInstances.Num(); ++Kind)
	{
		UInstancedStaticMeshComponent* Component = CasingInstances[Kind].Get();
		if (!Component || (Component->GetInstanceCount() == 0 && ByKind[Kind].IsEmpty()))
		{
			continue;
		}
		Component->ClearInstances();
		if (!ByKind[Kind].IsEmpty())
		{
			Component->AddInstances(ByKind[Kind], false, true);
		}
	}
}

bool UFightSubsystem::FindDrawnMuzzle(colony::Entity Shooter, FVector& InOutMuzzle) const
{
	// Farther than this from the sim's muzzle point, the drawn gun is somewhere else (a ragdoll, a stale frame): keep the sim's.
	constexpr double MaxOffCm = 160.0;
	FVector Found = FVector::ZeroVector;
	bool bFound = false;
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const bool bMe = Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() == Shooter;
	if (bMe && Protagonist->GetBody() && Protagonist->GetBody()->IsFirstPerson())
	{
		if (const UGunRangeSubsystem* Range = GetWorld()->GetSubsystem<UGunRangeSubsystem>())
		{
			bFound = Range->GetViewMuzzle(Found);
		}
	}
	if (!bFound)
	{
		// A rigged war machine (the Centroid's turret, the trooper's arm gun): its muzzle bone, wherever the turret points.
		if (const USimAnimalSubsystem* Machines = GetWorld()->GetSubsystem<USimAnimalSubsystem>())
		{
			if (const ASimAnimalActor* Machine = Machines->FindAnimal(Shooter); Machine && Machine->GetMuzzleLocation(Found))
			{
				// The sim's muzzle point is the body's, metres from a long machine's turret: take the drawn one.
				InOutMuzzle = Found;
				return true;
			}
		}
	}
	if (!bFound)
	{
		const UStaticMeshComponent* Gun = GetHeldGun(Shooter);
		if (!Gun || !Gun->IsVisible() || !Gun->GetStaticMesh())
		{
			return false;
		}
		// Guns are drawn with +X out of the barrel: the front face of the mesh's box, at its middle.
		const FBox Box = Gun->GetStaticMesh()->GetBoundingBox();
		const FVector Local(Box.Max.X, (Box.Min.Y + Box.Max.Y) * 0.5, (Box.Min.Z + Box.Max.Z) * 0.5);
		Found = Gun->GetComponentTransform().TransformPosition(Local);
		bFound = true;
	}
	if (!bFound || FVector::Dist(Found, InOutMuzzle) > MaxOffCm)
	{
		return false;
	}
	InOutMuzzle = Found;
	return true;
}

void UFightSubsystem::DrawShotStore(const colony::ThingView& View, float Scale) const
{
	// A gun with a magazine shows its rounds (docs/design/reloading.md), one without its store of shots.
	const bool bMagazine = View.magazineSize > 0;
	const int32 HoldsMost = bMagazine ? View.magazineSize : View.shotStoreSize;
	const int32 HoldsNow = bMagazine ? View.rounds : View.shotStore;
	if (HoldsMost <= 0)
	{
		return;
	}
	ImDrawList* Draw = ImGui::GetWindowDrawList();
	const ImVec2 At = ImGui::GetCursorScreenPos();
	const float Width = 240.0f * Scale;
	const float BarHeight = 4.0f * Scale;
	const float PipHeight = 3.0f * Scale;
	const float Gap = 2.0f * Scale;
	const bool bPips = HoldsMost > 1;
	const ImU32 Back = IM_COL32(25, 22, 10, 200);
	const ImU32 Yellow = IM_COL32(255, 214, 40, 245);
	const ImU32 Dim = IM_COL32(120, 100, 20, 230);
	// The bar: full while the gun is full; after the first shot it empties and fills again over the hidden cooldown,
	// like a stamina bar. With a magazine it fills over the reload.
	const bool bFilling = bMagazine ? View.reloading : View.refillSteps > 0;
	const float Filled = bMagazine ? (View.reloading ? FMath::Clamp(1.0f - static_cast<float>(View.reloadLeft) / static_cast<float>(FMath::Max(View.reloadTotal, 1)), 0.0f, 1.0f)
										: static_cast<float>(HoldsNow) / static_cast<float>(HoldsMost))
		: View.refillSteps > 0 ? FMath::Clamp(1.0f - static_cast<float>(View.refillLeft) / static_cast<float>(View.refillSteps), 0.0f, 1.0f) : 1.0f;
	Draw->AddRectFilled(At, ImVec2(At.x + Width, At.y + BarHeight), Back, BarHeight * 0.5f);
	if (Filled > 0.0f)
	{
		Draw->AddRectFilled(At, ImVec2(At.x + Width * Filled, At.y + BarHeight), bFilling ? Dim : Yellow, BarHeight * 0.5f);
	}
	// The shots left in the store, one pip each, under it (a one-shot gun has the bar alone).
	if (bPips)
	{
		const int32 Count = HoldsMost;
		const float PipGap = Count > 24 ? 1.0f * Scale : 2.0f * Scale;
		const float PipWidth = FMath::Max(1.0f, (Width - PipGap * static_cast<float>(Count - 1)) / static_cast<float>(Count));
		const float Top = At.y + BarHeight + Gap;
		for (int32 I = 0; I < Count; ++I)
		{
			const float X = At.x + static_cast<float>(I) * (PipWidth + PipGap);
			Draw->AddRectFilled(ImVec2(X, Top), ImVec2(X + PipWidth, Top + PipHeight), I < HoldsNow ? Yellow : Back);
		}
	}
	ImGui::Dummy(ImVec2(Width, BarHeight + (bPips ? Gap + PipHeight : 0.0f) + Gap));
}

UStaticMeshComponent* UFightSubsystem::GetHeldGun(colony::Entity Pawn) const
{
	const UWeaponDrawSubsystem* Weapons = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
	return Weapons ? Weapons->GetHandsComponent(Pawn) : nullptr;
}

int32 UFightSubsystem::GetHeldGuns() const
{
	const UWeaponDrawSubsystem* Weapons = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
	return Weapons ? Weapons->CountWeaponsInHands() : 0;
}

void UFightSubsystem::SpawnMeleeImpact(colony::ProjectileHitKind Kind, colony::Entity Attacker, colony::Entity Target, const FVector& At,
	const FVector& Direction, int32 Part, float Amount, float Stopped)
{
	// A blow knocks what lies loose where it lands (a severed head, gibs, guts), effects on or not.
	{
		const FVector Dir = Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		const float Speed = FMath::Clamp(260.0f + 12.0f * FMath::Max(Amount, 0.0f), 260.0f, 700.0f);
		if (ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()))
		{
			SeveredPiecesPushed += Loose->Blow(At, 35.0f, Dir + FVector(0.0, 0.0, 0.3), FMath::Max(4.0f, Amount) * Loose->GetRules().blowNs);
		}
		for (const TPair<uint32, TWeakObjectPtr<ASeveredPieceActor>>& Pair : SeveredPieces)
		{
			if (ASeveredPieceActor* Piece = Pair.Value.Get(); Piece && !Piece->IsLoose() && FVector::Dist(Piece->GetActorLocation(), At) < Piece->GetReachCm() + 25.0f)
			{
				Piece->Push(Dir * Speed + FVector(0.0, 0.0, Speed * 0.4f), At);
				++SeveredPiecesPushed;
			}
		}
		GorePushRadial(GetWorld(), At, 45.0f, Speed * 0.4f, Dir * Speed);
		// Clothes, curtains and flags give where it lands.
		if (UClothSubsystem* const Cloth = GetWorld()->GetSubsystem<UClothSubsystem>())
		{
			Cloth->Knock(At, Dir * (0.8f * Speed), 24.0f);
		}
	}
	if (!EffectsOn())
	{
		return;
	}
	EnsureEffects();
	FFightTracer Blow;
	Blow.Id = colony::kNoEntity;
	Blow.Shooter = Attacker;
	Blow.Start = At - Direction.GetSafeNormal() * 60.0f;
	Blow.Dir = Direction;
	Blow.bDirKnown = true;
	Blow.bEnded = true;
	Blow.End = At;
	Blow.HitKind = Kind;
	Blow.Target = Target;
	Blow.Part = Part;
	Blow.Amount = Amount;
	Blow.Stopped = Stopped;
	SpawnImpact(Blow);
	SpawnWeaponHitFx(Attacker, Target, At, Direction);
	SpawnBlowWeight(Attacker, Target, Direction, Amount);
}

// The weight of a creature's blow (docs/design/insect-motion.md "Hits"): its clip stops short as it strikes, a struck
// creature rocks by the two weights, and a heavy one's blow beats dust from the ground under the one struck.
void UFightSubsystem::SpawnBlowWeight(colony::Entity Attacker, colony::Entity Target, const FVector& Direction, float Amount)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const USimAnimalSubsystem* Animals = GetWorld() ? GetWorld()->GetSubsystem<USimAnimalSubsystem>() : nullptr;
	ASimAnimalActor* Striker = Animals && Attacker != colony::kNoEntity ? Animals->FindAnimal(Attacker) : nullptr;
	if (!Striker || !Bridge || !Bridge->GetDefs() || Target == colony::kNoEntity)
	{
		return;
	}
	Striker->LandBlow();
	const colony::Snapshot& Snap = Bridge->GetCurrentSnapshot();
	const colony::ThingView* By = Snap.find(Attacker);
	const colony::ThingView* On = Snap.find(Target);
	FVector Ground;
	if (!By || !On || !By->def.valid() || !On->def.valid() || !Bridge->GetBlendedLocation(Target, Ground))
	{
		return;
	}
	const colony::Def& StruckDef = Bridge->GetDefs()->get(On->def);
	const float ByKg = colony::bodyMassKg(Bridge->GetDefs()->get(By->def));
	// Machines rock in SpawnImpact.
	if (ASimAnimalActor* Struck = Animals->FindAnimal(Target); Struck && StruckDef.text("race.intelligence") != "Mechanoid")
	{
		Struck->Jolt(Direction, FMath::Clamp(Amount / 20.0f, 0.2f, 1.0f) * colony::strikeWeight(ByKg, colony::bodyMassKg(StruckDef), 1.8f));
	}
	if (ByKg < FightDustFromKg)
	{
		return;
	}
	if (UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
	{
		FLinearColor Tint;
		bool bTint = false;
		const EImpactDust Dust = FightImpactDust(Bridge, colony::ProjectileHitKind::Ground, colony::kNoEntity, Ground, Tint, bTint);
		Blast->AddSlamImpact(Ground, Direction.GetSafeNormal2D(), FMath::Clamp(ByKg / 900.0f, 0.15f, 0.8f), Dust);
	}
}

// A weapon's own burst on a blow (defs `visual.hitFx`): the zeushammer's electricity (sneed 2026-11-23: "when it hits
// something it bursts electricity; if it hits something mechanical the burst is far larger"): a spray of blue-white
// arcs and hot sparks with a cold flash of light, `mechScale` times bigger on a mechanoid.
void UFightSubsystem::SpawnWeaponHitFx(colony::Entity Attacker, colony::Entity Target, const FVector& At, const FVector& Direction, float Boost)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetDefs() || Attacker == colony::kNoEntity)
	{
		return;
	}
	const colony::Snapshot& Snap = Bridge->GetCurrentSnapshot();
	const colony::ThingView* Hitter = Snap.find(Attacker);
	if (!Hitter || !Hitter->weapon.valid())
	{
		return;
	}
	const colony::Def& Weapon = Bridge->GetDefs()->get(Hitter->weapon);
	if (Weapon.text("visual.hitFx.kind") != "electric")
	{
		return;
	}
	const colony::ThingView* Struck = Target != colony::kNoEntity ? Snap.find(Target) : nullptr;
	const bool bMech = Struck && Bridge->GetDefs()->get(Struck->def).text("race.intelligence") == "Mechanoid";
	const float Scale = (bMech ? FMath::Max(1.0f, static_cast<float>(Weapon.number("visual.hitFx.mechScale", 3.0))) : 1.0f) * FMath::Max(1.0f, Boost);
	const FVector Back = (-Direction.GetSafeNormal() + FVector::UpVector * 0.35f).GetSafeNormal();
	++ElectricBursts;
	SpawnBurst(EFightParticle::Arc, At, Back, FMath::RoundToInt(16.0f * Scale), 750.0f * FMath::Sqrt(Scale), 1.2f, 1.8f, 0.16f, 120.0f);
	SpawnBurst(EFightParticle::Arc, At, FVector::UpVector, FMath::RoundToInt(6.0f * Scale), 260.0f, 1.6f, 3.2f, 0.09f, 0.0f);
	SpawnBurst(EFightParticle::Spark, At, Back, FMath::RoundToInt(10.0f * Scale), 520.0f, 0.9f, 2.4f, 0.45f, 980.0f);
	FlashLight(At, FLinearColor(0.55f, 0.75f, 1.0f), FightLightIntensity * 1.5f * Scale);
}

void UFightSubsystem::SpawnExecutionFx(colony::Entity Killer, colony::Entity Victim, const FVector& At, const FVector& Direction, bool bBurns)
{
	if (!bBurns)
	{
		SpawnWeaponHitFx(Killer, Victim, At, Direction, 1.6f);
		return;
	}
	// A plasma edge: the cut glows, spits a few sparks and seals; hardly any blood.
	const FVector Back = (-Direction.GetSafeNormal() + FVector::UpVector * 0.5f).GetSafeNormal();
	SpawnBurst(EFightParticle::Spark, At, Back, 14, 240.0f, 1.1f, 1.8f, 0.55f, 700.0f);
	SpawnBurst(EFightParticle::Spark, At, FVector::UpVector, 8, 70.0f, 1.3f, 1.2f, 0.9f, 60.0f);
	FlashLight(At, FLinearColor(1.0f, 0.42f, 0.12f), FightLightIntensity * 0.8f, 350.0f);
}

void UFightSubsystem::SpawnGroundSlam(colony::Entity Attacker, const FVector& Ground, const FVector& Direction)
{
	++GroundSlams;
	const FVector Up = FVector::UpVector;
	// Photographed dust in the ground's own colour: a ring racing out low, a column up the middle, grit and haze (sneed
	// 2026-12-04: "hammer hits into the ground make the polygon white dust, not dirt or whatever it hits").
	FLinearColor Tint;
	bool bTint = false;
	const EImpactDust Dust = FightImpactDust(BridgeSource.Get(), colony::ProjectileHitKind::Ground, colony::kNoEntity, Ground, Tint, bTint);
	if (UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
	{
		Blast->AddSlamImpact(Ground, Direction, 1.0f, Dust);
		// A faint scorch where the charged head struck. (It was the blood pool's decal: sneed 2026-12-10 "leaves a weird red
		// patch". The ground bleeds nothing.)
		Blast->AddSlamScorch(Ground, Up, 0.45f, 0.35f);
	}
	++SurfaceDusts;
	// The weapon's own electricity (the zeushammer), bigger than on a body: it all goes into the ground.
	SpawnWeaponHitFx(Attacker, colony::kNoEntity, Ground + Up * 8.0f, -Up, 1.8f);
	if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>())
	{
		const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
		const FVector Eye = Controller && Controller->PlayerCameraManager ? Controller->PlayerCameraManager->GetCameraLocation() : Ground;
		const float Near = FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(Eye, Ground)) / 2500.0f, 0.0f, 1.0f);
		if (Near > 0.0f)
		{
			Feel->AddShake(1.6f * Near, 0.35f, 18.0f);
		}
	}
	if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
	{
		Sounds->PlayCue(Sounds->HasCue(TEXT("Impact_Ground")) ? TEXT("Impact_Ground") : TEXT("Zeus_Hit"), Ground);
	}
}

void UFightSubsystem::OnBodyImpact(const colony::Event& Event)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	// The sim's height, kept over the drawn ground.
	const int32 Level = colony::Map::footLevel(Event.cell.level);
	const float GroundM = Bridge->GetSim()->map().heightAt(Event.x, Event.y, Level);
	const FVector Ground = Bridge->SimToWorld(Event.x, Event.y, Level);
	const FVector At = Ground + FVector(0.0, 0.0, FMath::Max(0.0f, Event.z - GroundM) * 100.0f);
	const FString What = UTF8_TO_TCHAR(Event.message.c_str());
	const bool bGround = What == TEXT("ground");
	const bool bWall = What == TEXT("wall");
	const bool bWater = What == TEXT("water");  // fallen into deep water (falls.md)
	const bool bJaws = What == TEXT("jaws") || What == TEXT("shake") || What == TEXT("snap");
	const float Hard = FMath::Clamp(Event.amount / 14.0f, 0.0f, 1.0f);  // metres a second, for the ones that strike something
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (bGround && Event.amount > 2.5f)
	{
		FLinearColor Tint;
		bool bTint = false;
		const EImpactDust Dust = FightImpactDust(Bridge, colony::ProjectileHitKind::Ground, colony::kNoEntity, Ground, Tint, bTint);
		if (UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
		{
			Blast->AddSlamImpact(Ground, FVector::ZeroVector, 0.5f + 0.5f * Hard, Dust);
		}
	}
	// Teeth that find someone sound as the melee blow they are (MeleeHit); only a snap at the air is heard from here.
	if (Sounds && (!bJaws || What == TEXT("snap")))
	{
		const FString Under = bGround ? Sounds->SurfaceAt(At, Level) : FString();
		const TCHAR* Cue = bGround ? (Under == TEXT("Stone") ? TEXT("Hit_Blunt_Stone") : Under == TEXT("Wood") ? TEXT("Hit_Blunt_Wood") : Under == TEXT("Steel") ? TEXT("Hit_Blunt_Steel") : TEXT("Hit_Blunt_Dirt")) : bWater ? TEXT("Impact_Water") : bWall ? TEXT("Hit_Blunt_Stone") : bJaws ? TEXT("Flesh_Bite") : TEXT("Flesh_Blunt");
		if (bJaws)
		{
			Sounds->PlayCue(Sounds->HasCue(Cue) ? Cue : TEXT("Flesh_Blunt"), At);
		}
		else if (Event.amount > 1.5f)
		{
			// A body of about 75 kg: louder the harder it lands, and always a body under it.
			const float Energy = 6.1f * Event.amount;
			Sounds->PlayBlow(Cue, At, Energy, 75.0f);
			if (bGround || bWall)
			{
				Sounds->PlayBlow(TEXT("Flesh_Blunt"), At, Energy, 75.0f, 0.7f);
			}
		}
	}
	if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>())
	{
		const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
		const FVector Eye = Controller && Controller->PlayerCameraManager ? Controller->PlayerCameraManager->GetCameraLocation() : At;
		const float Near = FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(Eye, At)) / 1800.0f, 0.0f, 1.0f);
		const float Shake = bJaws ? 0.6f : Hard;
		if (Near * Shake > 0.05f)
		{
			Feel->AddShake(1.1f * Near * Shake, 0.25f, 16.0f);
		}
	}
}

// Downed and dead pawns fall; pawns that get up are put back on their feet; armed pawns show their gun.
void UFightSubsystem::SyncPawns()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Bridge || !Pawns)
	{
		return;
	}
	const int64 Now = Bridge->GetSteps();
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (View.category != colony::ThingCategory::Pawn)
		{
			continue;
		}
		ASimPawnActor* Actor = Pawns->FindPawn(View.id);
		if (!Actor)
		{
			continue;
		}
		// A pawn downed by its torso and awake crawls instead of going limp (body-health.md parts D and E).
		// Carried (rescue, capture, X), even one that was crawling, it goes limp so it can ride over the shoulder
		// (sneed 2026-12-07: carried pawns stayed glued in the crawl clip, spinning like a pinata).
		const bool bDown = (View.downed && (!View.crawling || View.carriedBy != colony::kNoEntity)) || View.dead;
		if (bDown && Actor->IsPunted())
		{
			Actor->EndPuntLimp();  // punted, then out cold or dead: it stays limp
		}
		if (bDown && !Actor->IsRagdoll() && !View.struckStill)  // held by the blow that felled it: it falls when that lets go (hitstop.md)
		{
			FVector Impulse = FVector::ZeroVector;
			if (const TPair<FVector, int64>* Recent = RecentImpulse.Find(entt::to_integral(View.id)); Recent && Now - Recent->Value <= 9)
			{
				Impulse = Recent->Key;
			}
			if (const TPair<FVector, int64>* Flung = ExecutionFling.Find(entt::to_integral(View.id)); Flung && Now - Flung->Value <= FightExecuteSteps)
			{
				Impulse = (Flung->Key + FVector(0.0, 0.0, FightExecuteLift)) * FightExecuteImpulse;
			}
			if (Bridge->GetDefs() && View.def.valid())
			{
				Actor->SetBodyMassKg(colony::bodyMassKg(Bridge->GetDefs()->get(View.def), Actor->GetOwnScale()));  // body-weights.md
			}
			Actor->StartRagdoll(Impulse);
			if (Actor->IsRagdoll())
			{
				++RagdollsStarted;
				// Killed or knocked out by a blast: thrown by it like the corpses already lying there (sneed, 2026-11-22).
				if (UBlastFxSubsystem* Blasts = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
				{
					Blasts->ThrowNewRagdoll(*Actor);
				}
			}
		}
		else if (!bDown && Actor->IsRagdoll() && !Actor->IsPunted())
		{
			Actor->StopRagdoll();
		}
	}
	// Severed pieces (body-health.md part F): one thrown from its body when the sim first shows it, gone when the sim
	// has let it rot away. A piece whose body has no actor yet waits for it.
	TSet<uint32> Lying;
	for (const colony::SeveredPieceView& Piece : Bridge->GetCurrentSnapshot().severedPieces)
	{
		Lying.Add(Piece.id);
		if (SeveredPieces.Contains(Piece.id))
		{
			continue;
		}
		if (ASimPawnActor* From = Pawns->FindPawn(Piece.from))
		{
			// An executed body's head flies off along the swing (NoteExecution).
			FVector Fling = FVector::ZeroVector;
			if (const TPair<FVector, int64>* Flung = ExecutionFling.Find(entt::to_integral(Piece.from));
				Flung && Piece.bit == colony::kSeveredHead && Now - Flung->Value <= FightExecuteSteps)
			{
				Fling = Flung->Key * FightExecuteHeadSpeed + FVector(0.0, 0.0, FightExecuteHeadUp);
			}
			const UExecutionSubsystem* Executions = UExecutionSubsystem::Get(GetWorld());
			if (Executions && Fling.IsNearlyZero())
			{
				Executions->GetFling(Piece.from, Fling);  // one put to death on the ground: the head drops, it isn't knocked off
			}
			ASeveredPieceActor* Thrown = From->SpawnSeveredPiece(Piece.bit, Fling.IsNearlyZero() ? nullptr : &Fling);
			SeveredPieces.Add(Piece.id, Thrown);
			SeveredPiecesThrown += Thrown ? 1 : 0;
		}
	}
	for (auto It = SeveredPieces.CreateIterator(); It; ++It)
	{
		if (!Lying.Contains(It.Key()))
		{
			if (ASeveredPieceActor* Gone = It.Value().Get())
			{
				Gone->Destroy();
			}
			It.RemoveCurrent();
		}
	}
}

ASeveredPieceActor* UFightSubsystem::FindHeadOf(colony::Entity From) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (Bridge && From != colony::kNoEntity)
	{
		for (const colony::SeveredPieceView& Piece : Bridge->GetCurrentSnapshot().severedPieces)
		{
			const TWeakObjectPtr<ASeveredPieceActor>* Shown = Piece.from == From && Piece.bit == colony::kSeveredHead ? SeveredPieces.Find(Piece.id) : nullptr;
			if (Shown && Shown->IsValid())
			{
				return Shown->Get();
			}
		}
	}
	return nullptr;
}

void UFightSubsystem::NoteExecution(colony::Entity Attacker, colony::Entity Victim, const FVector& At, const FVector& Dir)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || Victim == colony::kNoEntity)
	{
		return;
	}
	FVector Flat(Dir.X, Dir.Y, 0.0);
	Flat = Flat.GetSafeNormal();
	if (Flat.IsNearlyZero())
	{
		return;
	}
	ExecutionFling.Add(entt::to_integral(Victim), TPair<FVector, int64>(Flat, Bridge->GetSteps()));
	++ExecutionsSeen;
	// The zeushammer's burst, far bigger than a plain blow's (a weapon with no burst shows none).
	SpawnWeaponHitFx(Attacker, Victim, At, Flat, FightExecuteBurst);
}

void UFightSubsystem::PushSeveredPieces(const FVector& From, const FVector& To, const FVector& Dir, float Damage)
{
	// The first loose thing in its way takes it, whatever it is, by its own shape and weight.
	if (ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()); Loose && Loose->Shot(From, To, Damage))
	{
		++SeveredPiecesPushed;
	}
	// A bullet whose line passes through a severed limb or head knocks it along (cosmetic: the sim's bullet goes on to
	// what it hit). A rifle round sends a forearm about 2.5 m/s; more damage, harder.
	for (const TPair<uint32, TWeakObjectPtr<ASeveredPieceActor>>& Pair : SeveredPieces)
	{
		ASeveredPieceActor* Piece = Pair.Value.Get();
		if (!Piece || Piece->IsLoose())
		{
			continue;
		}
		const FVector Middle = Piece->GetActorLocation();
		const FVector Closest = FMath::ClosestPointOnSegment(Middle, From, To);
		if (FVector::Dist(Closest, Middle) > Piece->GetReachCm())
		{
			continue;
		}
		const float Speed = FMath::Clamp(120.0f + 14.0f * FMath::Max(Damage, 0.0f), 150.0f, 600.0f);
		Piece->Push(Dir * Speed + FVector(0.0, 0.0, Speed * 0.35f), Closest);
		++SeveredPiecesPushed;
	}
	// Gibs, organs and guts on the line too.
	GorePushLine(GetWorld(), From, To, Dir, Damage);
	// And the cloth where it hit, or that it went through on its way.
	if (UClothSubsystem* const Cloth = GetWorld()->GetSubsystem<UClothSubsystem>())
	{
		Cloth->Shot(From, To, Dir, Damage);
	}
}

void UFightSubsystem::UpdateLooseKicks(const USimSubsystem& Bridge)
{
	UWorld* World = GetWorld();
	TArray<AGoreGibActor*> Gibs;
	AGoreGibActor::GetLive(World, Gibs);
	// What the one rule for loose things moves is walked into and struck there, by its weight (ULooseSubsystem).
	Gibs.RemoveAll([](const AGoreGibActor* Gib) { return Gib->IsLoose(); });
	TArray<AGoreRopeActor*> Ropes;
	AGoreRopeActor::GetLive(World, Ropes);
	TArray<ASeveredPieceActor*> Pieces;
	for (const TPair<uint32, TWeakObjectPtr<ASeveredPieceActor>>& Pair : SeveredPieces)
	{
		if (Pair.Value.IsValid() && !Pair.Value->IsLoose())
		{
			Pieces.Add(Pair.Value.Get());
		}
	}
	if (Gibs.Num() == 0 && Ropes.Num() == 0 && Pieces.Num() == 0)
	{
		LastMeleePhase.Reset();
		LastKicked.Reset();
		return;
	}
	const double Now = GameClock::Seconds();
	for (auto It = LastKicked.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || Now - It.Value() > 2.0)
		{
			It.RemoveCurrent();
		}
	}
	const auto Ready = [this, Now](AActor* Thing) { const double* When = LastKicked.Find(Thing); return !When || Now - *When > 0.4; };
	const auto Kick = [&](AActor* Thing, const FVector& Delta, const FVector& At)
	{
		LastKicked.Add(Thing, Now);
		++LooseKicks;
		if (ASeveredPieceActor* Piece = Cast<ASeveredPieceActor>(Thing))
		{
			Piece->Push(Delta, At);
		}
		else if (AGoreGibActor* Gib = Cast<AGoreGibActor>(Thing))
		{
			Gib->Push(Delta);
		}
		else if (AGoreRopeActor* Rope = Cast<AGoreRopeActor>(Thing))
		{
			Rope->Push(Delta, At, 25.0f);
		}
	};
	// Everything loose with where it is.
	TArray<TPair<AActor*, FVector>> Loose;
	for (ASeveredPieceActor* Piece : Pieces)
	{
		Loose.Add({Piece, Piece->GetActorLocation()});
	}
	for (AGoreGibActor* Gib : Gibs)
	{
		Loose.Add({Gib, Gib->GetActorLocation()});
	}
	for (AGoreRopeActor* Rope : Ropes)
	{
		Loose.Add({Rope, Rope->GetMiddle()});
	}
	TMap<uint32, uint8> Phases;
	for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
	{
		if (View.category != colony::ThingCategory::Pawn || View.dead || View.downed)
		{
			continue;
		}
		const uint32 Id = static_cast<uint32>(entt::to_integral(View.id));
		Phases.Add(Id, static_cast<uint8>(View.meleePhase));
		FVector Here;
		if (!Bridge.GetBlendedLocation(View.id, Here))
		{
			continue;
		}
		const FVector Facing = FVector(View.facingX, View.facingY, 0.0).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		// A swing's blow (its wind-up just ended): whatever lies within its reach in front flies off along the swing.
		const uint8* Was = LastMeleePhase.Find(Id);
		const bool bBlow = Was && *Was == static_cast<uint8>(colony::MeleePhase::Windup) && View.meleePhase != colony::MeleePhase::Windup;
		// A foot going through it: a pawn walking or running knocks what lies at its feet along.
		const FVector Walk(View.vx * colony::kStepsPerRealSecondAt1x * 100.0f, View.vy * colony::kStepsPerRealSecondAt1x * 100.0f, 0.0f);
		const bool bMoving = Walk.Size2D() > 90.0;
		if (!bBlow && !bMoving)
		{
			continue;
		}
		for (const TPair<AActor*, FVector>& Each : Loose)
		{
			const FVector Off = Each.Value - Here;
			const double Flat = Off.Size2D();
			if (Flat > 170.0 || FMath::Abs(Off.Z) > 200.0 || !Ready(Each.Key))
			{
				continue;
			}
			if (bBlow && Flat < 160.0 && FVector::DotProduct(FVector(Off.X, Off.Y, 0.0).GetSafeNormal(), Facing) > 0.25)
			{
				Kick(Each.Key, Facing * 420.0f + FVector(0.0, 0.0, 200.0f), Each.Value - Facing * 5.0);
			}
			else if (bMoving && Flat < 32.0 && Off.Z < 45.0)
			{
				Kick(Each.Key, Walk * 1.3f + FVector(0.0, 0.0, 120.0f), Each.Value - Walk.GetSafeNormal() * 5.0);
			}
		}
	}
	LastMeleePhase = MoveTemp(Phases);
}

int32 UFightSubsystem::GetSeveredPiecesShown() const
{
	int32 Shown = 0;
	for (const TPair<uint32, TWeakObjectPtr<ASeveredPieceActor>>& Piece : SeveredPieces)
	{
		Shown += Piece.Value.IsValid() ? 1 : 0;
	}
	return Shown;
}

// ---------------------------------------------------------------------------
// The protagonist's gun.

bool UFightSubsystem::ComputeAimPoint(FVector& OutWorldPoint, colony::Entity* OutPawnHit, colony::DrawnAim* OutDrawn) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (OutPawnHit)
	{
		*OutPawnHit = colony::kNoEntity;
	}
	if (OutDrawn)
	{
		*OutDrawn = colony::DrawnAim{};
	}
	if (!Bridge || !Bridge->GetSim() || !Protagonist || !Protagonist->IsDirectMode() || !Protagonist->GetBody())
	{
		return false;
	}
	const AProtagonistPawn* Body = Protagonist->GetBody();
	const FVector Direction = Body->GetViewDirection().GetSafeNormal();
	// Third person: the ray starts at the colonist's side of the camera, so a wall behind the colonist doesn't count.
	// (The view's distance now: closer while aiming, none in first person.)
	const FVector Start = Body->GetViewLocation() + Direction * Body->GetEffectiveArmLength();
	const FVector A = (Start - Bridge->GetWorldOrigin()) / 100.0;
	const FVector B = A + Direction * FightAimRangeM;
	const colony::Entity Pawn = Protagonist->GetControlled();
	const colony::Snapshot& Snap = Bridge->GetCurrentSnapshot();
	const colony::ThingView* View = Snap.find(Pawn);
	const colony::CellPos OwnCell{FMath::FloorToInt32(View ? View->x : 0.0f), FMath::FloorToInt32(View ? View->y : 0.0f), 0};
	const colony::CombatSystem& Combat = Bridge->GetSim()->combat();
	const float Ax = static_cast<float>(A.X), Ay = static_cast<float>(A.Y), Az = static_cast<float>(A.Z);
	const float Bx = static_cast<float>(B.X), By = static_cast<float>(B.Y), Bz = static_cast<float>(B.Z);
	// The world: ground, rock and buildings (bodies come next, as they are drawn).
	const colony::TraceHit World = Combat.trace(Ax, Ay, Az, Bx, By, Bz, 0, Pawn, OwnCell, false);
	double BestCm = (World.kind != colony::ProjectileHitKind::None ? static_cast<double>(World.t) : 1.0) * FightAimRangeM * 100.0;
	FVector BestPoint = World.kind != colony::ProjectileHitKind::None ? FightSimToWorldUnits(*Bridge, World.x, World.y, World.z)
	                                                                  : FightSimToWorldUnits(*Bridge, Bx, By, Bz);
	colony::Entity BestPawn = colony::kNoEntity;
	const char* BestPart = nullptr;
	// Bodies as drawn this frame: what the crosshair is on is what gets hit (docs/design/aiming.md).
	TSet<uint32> NoSkeleton;
	if (const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
	{
		for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Entry : Pawns->GetPawns())
		{
			const ASimPawnActor* Actor = Entry.Value.Get();
			if (!Actor || Actor->GetThing() == Pawn)
			{
				continue;
			}
			const colony::ThingView* Other = Snap.find(Actor->GetThing());
			if (!Other || (Other->dead && !Bridge->GetSim()->health().takesCorpseHits(Actor->GetThing())))
			{
				continue;  // a dead body that can't be cut up doesn't stop bullets in the sim (a person's corpse does)
			}
			// Quick test: the body's middle against the ray, with room for a reach or a lying body.
			const FVector Middle = Actor->GetActorLocation() + FVector(0.0, 0.0, 90.0 * Actor->GetBodyScale());
			const double Along = FVector::DotProduct(Middle - Start, Direction);
			if (Along < 0.0 || Along > BestCm + 250.0 || FVector::DistSquared(Start + Direction * Along, Middle) > FMath::Square(250.0 * Actor->GetBodyScale()))
			{
				continue;
			}
			DrawnHit::FResult Hit;
			bool bSkeleton = false;
			if (Actor->TraceDrawnBody(Start, Direction, BestCm, Hit, bSkeleton) && Hit.DistanceCm < BestCm)
			{
				BestCm = Hit.DistanceCm;
				BestPoint = Hit.Point;
				BestPawn = Actor->GetThing();
				BestPart = Hit.Part;
			}
			if (!bSkeleton)
			{
				NoSkeleton.Add(Entry.Key);
			}
		}
	}
	// Animals, war machines and other bodies without humanlike bones: the sim's own hitboxes. Machines and animals are drawn
	// by USimAnimalSubsystem, not as pawn actors, so they were never in NoSkeleton and the crosshair on a machine aimed at
	// the ground behind it: from the shooter's side the bullet then passed beside it at a few metres (sneed 2026-12-10, "im
	// not even hitting this robot").
	const colony::TraceHit Sims = Combat.trace(Ax, Ay, Az, Bx, By, Bz, 0, Pawn, OwnCell);
	const USimPawnSubsystem* PawnActors = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const bool bDrawnAsPawn = PawnActors && Sims.kind == colony::ProjectileHitKind::Pawn && PawnActors->FindPawn(Sims.thing) &&
		!NoSkeleton.Contains(entt::to_integral(Sims.thing));
	if (Sims.kind == colony::ProjectileHitKind::Pawn && !bDrawnAsPawn && Sims.thing != Pawn &&
		static_cast<double>(Sims.t) * FightAimRangeM * 100.0 < BestCm)
	{
		BestPoint = FightSimToWorldUnits(*Bridge, Sims.x, Sims.y, Sims.z);
		BestPawn = Sims.thing;
		BestPart = nullptr;
	}
	OutWorldPoint = BestPoint;
	if (OutPawnHit)
	{
		*OutPawnHit = BestPawn;
	}
	const colony::ThingView* Target = BestPawn != colony::kNoEntity && BestPart ? Snap.find(BestPawn) : nullptr;
	const USimPawnSubsystem* PawnsNow = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* TargetActor = Target && PawnsNow ? PawnsNow->FindPawn(BestPawn) : nullptr;
	if (OutDrawn && Target && TargetActor)
	{
		const int Part = Combat.hitboxPart(BestPawn, BestPart);
		if (Part >= 0)
		{
			// The spot as offsets on the map from where the sim has the pawn now (not its drawn yaw: the drawn body turns on
			// its own, so a spot in its frame landed tens of cm off on the sim's facing). The sim puts it back on the pawn as
			// it stands when the shot goes.
			const FVector SimPoint = (BestPoint - Bridge->GetWorldOrigin()) / 100.0;
			const float Ground = Bridge->GetSim()->map().heightAt(Target->x, Target->y);
			OutDrawn->pawn = BestPawn;
			OutDrawn->part = Part;
			OutDrawn->dx = static_cast<float>(SimPoint.X) - Target->x;
			OutDrawn->dy = static_cast<float>(SimPoint.Y) - Target->y;
			OutDrawn->up = static_cast<float>(SimPoint.Z) - Ground;
		}
	}
	return true;
}

bool UFightSubsystem::Fire(float ChargeSeconds)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Protagonist || !Protagonist->IsDirectMode() || Bridge->GetSpeed() == 0)
	{
		return false;
	}
	const colony::Entity Pawn = Protagonist->GetControlled();
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Pawn);
	if (!View || View->downed || View->dead)
	{
		return false;
	}
	if (!View->weapon.valid() || !Bridge->GetDefs() || !Bridge->GetDefs()->get(View->weapon).has("verbs"))
	{
		// No gun in hand: nothing to fire (a melee weapon or fists swing instead, UWeaponDrawSubsystem).
		bNoGunMessage = true;
		return false;
	}
	// One order per sim step; and only when the gun can take it (the sim refuses anything else).
	if (Bridge->GetSteps() <= LastFireStep || Bridge->GetSim()->combat().shotReadyIn(Pawn) > 0)
	{
		return false;
	}
	FVector Aim;
	colony::DrawnAim Drawn;
	if (!ComputeAimPoint(Aim, nullptr, &Drawn))
	{
		return false;
	}
	// Never a shot out behind the body (sneed 2026-12-03: "I shoot them facing away, fix that: I turn around and shoot
	// them"): a body facing more than FightShotFaceDegrees off the shot turns to it first (PawnActor turns it while
	// IsTurningToShoot), and the shot goes once it faces it, at most FightTurnToShootSeconds later.
	if (const USimPawnSubsystem* FacePawns = GetWorld()->GetSubsystem<USimPawnSubsystem>(); FacePawns && FacePawns->FindPawn(Pawn))
	{
		const ASimPawnActor* Shooter = FacePawns->FindPawn(Pawn);
		const FVector2D Way = FVector2D(Aim - Shooter->GetActorLocation()).GetSafeNormal();
		const FVector2D Facing = FVector2D(Shooter->GetActorForwardVector()).GetSafeNormal();
		const bool bFacing = Way.IsNearlyZero() || FVector2D::DotProduct(Way, Facing) >= FMath::Cos(FMath::DegreesToRadians(FightShotFaceDegrees));
		if (!bFacing && (!bTurnShotPending || TurnToShootLeft > 0.0f))
		{
			if (!bTurnShotPending)
			{
				bTurnShotPending = true;
				TurnToShootLeft = FightTurnToShootSeconds;
				TurnToShootCharge = ChargeSeconds;
			}
			return false;
		}
		if (bTurnShotPending)
		{
			++ShotsAfterTurn;
		}
	}
	bTurnShotPending = false;
	TurnToShootLeft = 0.0f;
	const FVector Sim = (Aim - Bridge->GetWorldOrigin()) / 100.0;
	if (RideDraw::Rides(*View) && !Bridge->GetSim()->riding().inArc(Pawn, static_cast<float>(Sim.X), static_cast<float>(Sim.Y)))
	{
		return false;  // further round than a rider can turn (riding.md)
	}
	colony::ShootCommand Shot{Pawn, colony::kNoEntity, static_cast<float>(Sim.X), static_cast<float>(Sim.Y), static_cast<float>(Sim.Z), true};
	Shot.aimPawn = Drawn.pawn;
	Shot.aimPart = Drawn.part;
	Shot.aimDx = Drawn.dx;
	Shot.aimDy = Drawn.dy;
	Shot.aimUp = Drawn.up;
	Shot.charge = FMath::Max(0.0f, ChargeSeconds);
	Bridge->Submit(Shot);
	LastFireStep = Bridge->GetSteps();
	++FireOrders;
	return true;
}

bool UFightSubsystem::Reload()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Protagonist || !Protagonist->IsDirectMode() || Bridge->GetSpeed() == 0)
	{
		return false;
	}
	const colony::Entity Pawn = Protagonist->GetControlled();
	const colony::CombatSystem& Combat = Bridge->GetSim()->combat();
	// A launcher with a full tube but shells gone from its store (docs/design/launcher-ammo.md): R fills it from a crate.
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Pawn);
	const bool bWantsAmmo = View && View->ammoHolds > 0 && View->ammoLeft < View->ammoHolds;
	if (Combat.magazineSize(Pawn) <= 0 || (Combat.roundsLeft(Pawn) >= Combat.reloadTarget(Pawn) && !bWantsAmmo) || Combat.reloading(Pawn))
	{
		return false;
	}
	Bridge->Submit(colony::ReloadCommand{Pawn});
	return true;
}

bool UFightSubsystem::Patch()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Protagonist || !Protagonist->IsDirectMode() || Bridge->GetSpeed() == 0)
	{
		return false;
	}
	const colony::Entity Pawn = Protagonist->GetControlled();
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Pawn);
	if (!View || View->downed || View->dead || View->patchZone >= 0 || Bridge->GetSim()->health().worstBleedingZone(Pawn) < 0)
	{
		return false;
	}
	Bridge->Submit(colony::PatchCommand{Pawn});
	++PatchOrders;
	return true;
}

bool UFightSubsystem::ToggleCrouch()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::ThingView* View = Bridge && Protagonist && Protagonist->IsDirectMode() ? Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled()) : nullptr;
	if (!View)
	{
		return false;
	}
	const bool bCrouch = View->stance != colony::Stance::Crouching;
	Bridge->Submit(colony::SetStanceCommand{View->id, bCrouch ? colony::Stance::Crouching : colony::Stance::Standing});
	if (bCrouch)
	{
		AProtagonistPawn::SetSprintToggle(false);  // a sprint key left on would stand the body straight back up
	}
	return true;
}

bool UFightSubsystem::ToggleCover()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::ThingView* View = Bridge && Protagonist && Protagonist->IsDirectMode() ? Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled()) : nullptr;
	if (!View || View->downed || View->dead)
	{
		return false;
	}
	Bridge->Submit(colony::CoverCommand{View->id, !View->cover.on});
	return true;
}

bool UFightSubsystem::Slide()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::ThingView* View = Bridge && Protagonist && Protagonist->IsDirectMode() && Bridge->GetSim() ? Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled()) : nullptr;
	if (!View || View->downed || View->dead || View->cover.on || View->traverse.kind != colony::TraverseKind::None)
	{
		return false;
	}
	// Fast enough: the sim's own bar for a slide (the run's pace from the snapshot, metres a step).
	const float Pace = FVector2D(View->vx, View->vy).Size() * static_cast<float>(colony::kStepsPerRealSecondAt1x);
	if (Pace < Bridge->GetSim()->parkour().rules().slideMinSpeed)
	{
		return false;
	}
	Bridge->Submit(colony::SlideCommand{View->id});
	return true;
}

bool UFightSubsystem::ToggleProne()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::ThingView* View = Bridge && Protagonist && Protagonist->IsDirectMode() ? Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled()) : nullptr;
	if (!View)
	{
		return false;
	}
	Bridge->Submit(colony::SetStanceCommand{View->id, View->stance == colony::Stance::Prone ? colony::Stance::Standing : colony::Stance::Prone});
	return true;
}

bool UFightSubsystem::EquipNearest()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Bridge->GetDefs() || !Protagonist || !Protagonist->IsDirectMode())
	{
		return false;
	}
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	const colony::ThingView* Me = Snapshot.find(Protagonist->GetControlled());
	if (!Me || Me->downed || Me->dead)
	{
		return false;
	}
	colony::Entity Best = colony::kNoEntity;
	double BestDistance = FightEquipRangeM;
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category != colony::ThingCategory::Item || !View.def.valid())
		{
			continue;
		}
		const colony::Def& Def = Bridge->GetDefs()->get(View.def);
		if (Def.text("equipmentType") != "Primary" || !Def.has("verbs"))
		{
			continue;
		}
		const double Distance = FVector2D::Distance(FVector2D(Me->x, Me->y), FVector2D(View.x, View.y));
		if (Distance < BestDistance)
		{
			Best = View.id;
			BestDistance = Distance;
		}
	}
	if (Best == colony::kNoEntity)
	{
		EquipMessageSeconds = 2.0f;
		return false;
	}
	Bridge->Submit(colony::EquipCommand{Me->id, Best, true});  // a second one-handed melee weapon: the off hand
	return true;
}

void UFightSubsystem::UpdatePlayerInput()
{
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!Protagonist || !Protagonist->IsDirectMode() || !PC)
	{
		return;
	}
	// With a building in hand the mouse button plans it and R turns it (UHandsOnSubsystem), so the gun stays quiet.
	if (Protagonist->IsUnstucking())
	{
		return;  // F12 Unstuck: no actions while waiting (docs/design/earthworks.md)
	}
	if (const USimSubsystem* RideBridge = BridgeSource.Get(); RideBridge && RideBridge->GetSim())
	{
		const colony::ThingView* Rider = RideBridge->GetCurrentSnapshot().find(Protagonist->GetControlled());
		if (Rider && Rider->riding != 0 && !RideDraw::HasGunUp(*GetWorld(), *RideBridge, *Rider))
		{
			return;  // riding a drone: its minigun takes the mouse, Z/X fly it and E gets off (UProtagonistSubsystem, aircraft.md)
		}
	}
	const UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	const bool bBuilding = Orders && Orders->IsDirectBuilding();
	using Rim3DKeys::IsDown;
	using Rim3DKeys::WasPressed;
	// A charged gun (sneed 2026-11-23, the charge lance): hold the trigger to charge (up to `charge.maxSeconds` for up to
	// `charge.maxDamageFactor` times the damage), let go to fire; it fires by itself at `charge.forceSeconds`.
	const colony::Def* ChargeDef = nullptr;
	if (const USimSubsystem* ChargeBridge = BridgeSource.Get(); ChargeBridge && ChargeBridge->GetSim() && ChargeBridge->GetDefs())
	{
		const colony::ThingView* Me = ChargeBridge->GetCurrentSnapshot().find(Protagonist->GetControlled());
		if (Me && Me->weapon.valid() && ChargeBridge->GetDefs()->get(Me->weapon).number("charge.maxSeconds", 0.0) > 0.0)
		{
			ChargeDef = &ChargeBridge->GetDefs()->get(Me->weapon);
		}
	}
	if (ChargeDef || !HoldsLobber())
	{
		bAimingLob = false;
		LobShotLeft = 0.0f;
	}
	if (ChargeDef && !bBuilding)
	{
		const USimSubsystem* ChargeBridge = BridgeSource.Get();
		const bool bReady = ChargeBridge->GetSim()->combat().shotReadyIn(Protagonist->GetControlled()) <= 0;
		const float ForceAt = static_cast<float>(ChargeDef->number("charge.forceSeconds", 4.0));
		// A bow clicked while the next arrow is still coming (sneed 2026-12-07): it draws as soon as the arrow is on the string.
		const bool bBowCharge = ChargeDef->number("charge.drawSeconds", 0.0) > 0.0;
		if (bBowCharge && !bReady && WasPressed(PC, ERim3DAction::Attack))
		{
			bBowClickQueued = true;
		}
		if (!bBowCharge || bBowLetDown)
		{
			bBowClickQueued = false;
		}
		const bool bQueuedNow = bBowClickQueued && bReady && ChargeHeld < 0.0f;
		if ((IsDown(PC, ERim3DAction::Attack) || bQueuedNow) && bReady && ChargeBridge->GetSpeed() != 0 && !bBowLetDown)
		{
			bBowClickQueued = false;
			if (ChargeHeld < 0.0f)
			{
				ChargeHeld = 0.0f;
				if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
				{
					const FString Cue = UTF8_TO_TCHAR(colony::soundSlot(*ChargeDef, "charge").c_str());
					if (!Cue.IsEmpty() && Protagonist->GetBody())
					{
						Sounds->PlayCue(Cue, Protagonist->GetBody()->GetActorLocation());
					}
				}
			}
			ChargeHeld += Rim3DSlowTime::PlayerSeconds(GetWorld(), GetWorld()->GetDeltaSeconds());
			// forceSeconds 0 (the tech shotgun, sneed 2026-12-01 "holds like Cyberpunk"): a full charge is held as long as you like.
			if (ForceAt > 0.0f && ChargeHeld >= ForceAt && Fire(ChargeHeld))
			{
				ChargeHeld = -1.0f;
			}
		}
		// A bow drawn and not loosed (sneed 2026-12-04: "there's an animation to ... undraw"): R, a dive or a sprint lets the
		// string down without a shot; the arrow stays nocked (UWeaponDrawSubsystem eases the string and the hand back).
		if (ChargeHeld >= 0.0f && ChargeDef->number("charge.drawSeconds", 0.0) > 0.0 &&
			(WasPressed(PC, ERim3DAction::Reload) || WasPressed(PC, ERim3DAction::RollDash) || WasPressed(PC, ERim3DAction::Sprint) ||
			 WasPressed(PC, ERim3DAction::SwitchWeapon)))
		{
			ChargeHeld = -1.0f;
			bBowLetDown = true;
			++BowLetDowns;
		}
		if (bBowLetDown)
		{
			// Held on after a let-down: nothing until the button is let go and pressed again.
			bBowLetDown = IsDown(PC, ERim3DAction::Attack);
		}
		else if (ChargeHeld >= 0.0f)
		{
			// A bow lets go only once it is drawn (`charge.minSeconds`, its aiming time): a quick click draws and looses.
			const float MinAt = static_cast<float>(ChargeDef->number("charge.minSeconds", 0.0));
			if (!IsDown(PC, ERim3DAction::Attack) && ChargeHeld < MinAt && ChargeBridge->GetSpeed() != 0)
			{
				ChargeHeld += Rim3DSlowTime::PlayerSeconds(GetWorld(), GetWorld()->GetDeltaSeconds());
			}
			else if (!IsDown(PC, ERim3DAction::Attack))
			{
				Fire(ChargeHeld);
				ChargeHeld = -1.0f;
			}
		}
	}
	else if (HoldsLobber())
	{
		// A grenade launcher (any gun whose shell falls and bursts): the trigger held shows where the shell will go, let go
		// fires it. Diving, switching weapons or R puts it off.
		ChargeHeld = -1.0f;
		if (bBuilding)
		{
			bAimingLob = false;
		}
		else if (WasPressed(PC, ERim3DAction::Attack))
		{
			bAimingLob = true;
			LobShotLeft = 0.0f;
		}
		else if (bAimingLob && (WasPressed(PC, ERim3DAction::Reload) || WasPressed(PC, ERim3DAction::RollDash) || WasPressed(PC, ERim3DAction::SwitchWeapon)))
		{
			bAimingLob = false;
		}
		else if (bAimingLob && !IsDown(PC, ERim3DAction::Attack))
		{
			bAimingLob = false;
			LobShotLeft = FightLobShotSeconds;
		}
		if (LobShotLeft > 0.0f)
		{
			// Let go a moment before the gun can fire again, it still fires.
			LobShotLeft = Fire() || bTurnShotPending ? 0.0f : LobShotLeft - Rim3DSlowTime::PlayerSeconds(GetWorld(), GetWorld()->GetDeltaSeconds());
		}
	}
	else
	{
		ChargeHeld = -1.0f;
		if (!bBuilding && IsDown(PC, ERim3DAction::Attack))
		{
			Fire();
			if (AProtagonistPawn* const Shooter = Protagonist->GetBody())
			{
				Shooter->KeepShotSlow();
			}
		}
	}
	// A shot waiting for the body to turn goes as soon as it faces the crosshair (or the wait is up).
	if (bTurnShotPending)
	{
		TurnToShootLeft = FMath::Max(0.0f, TurnToShootLeft - Rim3DSlowTime::OwnSeconds(GetWorld(), GetWorld()->GetDeltaSeconds()));
		const bool bFired = Fire(TurnToShootCharge);
		if (!bFired && TurnToShootLeft <= 0.0f)
		{
			bTurnShotPending = false;  // could not shoot after all (the gun not ready, no aim)
		}
	}
	// Over a downed friend the rescue key carries them off and does nothing else, should it be bound to the reload's.
	const UHandsOnSubsystem* RescueHands = GetWorld()->GetSubsystem<UHandsOnSubsystem>();
	const bool bRescueKey = RescueHands && RescueHands->GetDownedOver() != colony::kNoEntity && RescueHands->IsDownedOverFriend() &&
		WasPressed(PC, ERim3DAction::Rescue);
	if (!bBuilding && !bRescueKey && !bAimingGrenade && WasPressed(PC, ERim3DAction::Reload))
	{
		Reload();
	}
	if (WasPressed(PC, ERim3DAction::Patch))
	{
		Patch();
	}
	// In the saddle or a seat (riding.md) there is no crouching, cover, rolling or throwing.
	if (const USimSubsystem* SeatBridge = BridgeSource.Get())
	{
		const colony::ThingView* Seated = SeatBridge->GetCurrentSnapshot().find(Protagonist->GetControlled());
		if (Seated && RideDraw::Rides(*Seated))
		{
			bAimingGrenade = false;
			return;
		}
	}
	// Up in the air with the flight spell that key goes down (ULevitateSubsystem), and there is no lying down or cover.
	const USimSubsystem* FloatBridge = BridgeSource.Get();
	const colony::ThingView* Floater = FloatBridge ? FloatBridge->GetCurrentSnapshot().find(Protagonist->GetControlled()) : nullptr;
	const bool bFloats = Floater && Floater->levitation.on;
	if (!bFloats && WasPressed(PC, ERim3DAction::Crouch))
	{
		// At a sprint the crouch key slides (parkour.md "More moves"); otherwise it crouches.
		if (!Slide())
		{
			ToggleCrouch();
		}
	}
	if (!bFloats && WasPressed(PC, ERim3DAction::TakeCover))
	{
		ToggleCover();
	}
	// In cover the aim key leans out round the side to shoot, and back in when it comes up (take-cover.md).
	if (USimSubsystem* CoverBridge = BridgeSource.Get())
	{
		const UProtagonistSubsystem* CoverProt = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		const colony::ThingView* CoverMe = CoverProt && CoverProt->IsDirectMode() ? CoverBridge->GetCurrentSnapshot().find(CoverProt->GetControlled()) : nullptr;
		const bool bWantLean = CoverMe && CoverMe->cover.on && IsDown(PC, ERim3DAction::AimBlock);
		if (CoverMe && bWantLean != bCoverAimSent && (CoverMe->cover.on || bCoverAimSent))
		{
			CoverBridge->Submit(colony::CoverAimCommand{CoverMe->id, bWantLean});
		}
		bCoverAimSent = bWantLean;
	}
	if (!bFloats && WasPressed(PC, ERim3DAction::Prone))
	{
		ToggleProne();
	}
	if (WasPressed(PC, ERim3DAction::EquipWeapon))
	{
		EquipNearest();
	}
	// T (sneed 2026-11-17): a dodge roll the way the movement keys point in third person, a dash in first person (the same
	// move in the sim; the first person camera stays level and blurs, UShooterFeelSubsystem). Left Alt no longer rolls.
	// The thrust shares nothing with the roll, but until the roll's default moves off the mouse wheel click a press there
	// with a thrusting weapon in hand is the thrust only (sneed 2026-11-29).
	const UWeaponDrawSubsystem* ThrustDraw = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
	const bool bThrustKey = Rim3DKeys::Get(ERim3DAction::RollDash) == Rim3DKeys::Get(ERim3DAction::Thrust) && ThrustDraw && ThrustDraw->CanThrust();
	if (WasPressed(PC, ERim3DAction::RollDash) && !bThrustKey)
	{
		Roll(FVector2D((IsDown(PC, ERim3DAction::MoveRight) ? 1.0 : 0.0) - (IsDown(PC, ERim3DAction::MoveLeft) ? 1.0 : 0.0),
			(IsDown(PC, ERim3DAction::MoveForward) ? 1.0 : 0.0) - (IsDown(PC, ERim3DAction::MoveBack) ? 1.0 : 0.0)));
	}
	// Grenades (sneed 2026-12-24: "clicking holding grenade shows throwing path too"): G held shows the way it will go, at the
	// locked-on enemy in third person or else at the crosshair; letting go throws. Right click puts it away again.
	// R reloads (sneed 2026-12-15); it picks the kind only while a grenade is held to throw.
	if (!bBuilding && bAimingGrenade && WasPressed(PC, ERim3DAction::NextGrenade))
	{
		NextGrenade();
	}
	if (bBuilding || (bAimingGrenade && WasPressed(PC, ERim3DAction::AimBlock)))
	{
		bAimingGrenade = false;
	}
	else if (WasPressed(PC, ERim3DAction::Grenade))
	{
		bAimingGrenade = true;
	}
	else if (bAimingGrenade && !bAimingForTest && !IsDown(PC, ERim3DAction::Grenade))
	{
		bAimingGrenade = false;
		ThrowGrenade();
	}
}

bool UFightSubsystem::Roll(const FVector2D& Input)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Protagonist || !Protagonist->IsDirectMode() || !Protagonist->GetBody() || Bridge->GetSpeed() == 0)
	{
		return false;
	}
	const colony::Entity Pawn = Protagonist->GetControlled();
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Pawn);
	if (!View || View->downed || View->dead || View->rollPhase != 0 || Bridge->GetSteps() <= LastFireStep)
	{
		return false;
	}
	// In the air there is nothing to dive off, and holding the key pulls out a glider (UGliderSubsystem) or takes the flight
	// spell higher (ULevitateSubsystem).
	if (View->gliding.on || View->levitation.on || View->thrown || View->traverse.kind != colony::TraverseKind::None)
	{
		return false;
	}
	// The keys are relative to the view; the sim wants a direction on the map (x east, y south as the map has it).
	const double Yaw = FMath::DegreesToRadians(static_cast<double>(Protagonist->GetBody()->GetYaw()));
	const FVector2D Ahead(FMath::Cos(Yaw), FMath::Sin(Yaw));
	const FVector2D Side(-Ahead.Y, Ahead.X);
	FVector2D Direction = Ahead * Input.Y + Side * Input.X;
	if (Direction.IsNearlyZero())
	{
		Direction = -Ahead;  // no key held: a backstep
	}
	Direction.Normalize();
	Bridge->Submit(colony::DodgeRollCommand{Pawn, static_cast<float>(Direction.X), static_cast<float>(Direction.Y)});
	LastFireStep = Bridge->GetSteps();
	return true;
}

bool UFightSubsystem::HoldsLobber() const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Protagonist)
	{
		return false;
	}
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled());
	return View && !View->downed && !View->dead && View->weapon.valid() && Bridge->GetSim()->combat().lobs(View->weapon);
}

colony::DefId UFightSubsystem::GetGrenadeChoice() const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Protagonist)
	{
		return colony::DefId{};
	}
	const colony::ExplosiveSystem& Explosives = Bridge->GetSim()->explosives();
	const colony::Entity Pawn = Protagonist->GetControlled();
	if (GrenadeChoice.valid() && Explosives.count(Pawn, GrenadeChoice) > 0)
	{
		return GrenadeChoice;
	}
	return Explosives.firstItem(Pawn);
}

bool UFightSubsystem::NextGrenade()
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Protagonist || !Protagonist->IsDirectMode())
	{
		return false;
	}
	const std::vector<colony::BeltStack> Stacks = Bridge->GetSim()->explosives().stacks(Protagonist->GetControlled());
	if (Stacks.size() < 2)
	{
		return false;
	}
	const colony::DefId Now = GetGrenadeChoice();
	size_t Index = 0;
	for (size_t I = 0; I < Stacks.size(); ++I)
	{
		if (Stacks[I].item == Now)
		{
			Index = I;
			break;
		}
	}
	GrenadeChoice = Stacks[(Index + 1) % Stacks.size()].item;
	return true;
}

bool UFightSubsystem::GrenadeAimSim(USimSubsystem& Bridge, colony::Entity Pawn, float& OutX, float& OutY) const
{
	const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Pawn);
	FVector Aim;
	if (!View || !ComputeAimPoint(Aim))
	{
		return false;
	}
	const FVector Sim = (Aim - Bridge.GetWorldOrigin()) / 100.0;
	OutX = static_cast<float>(Sim.X);
	OutY = static_cast<float>(Sim.Y);
	return true;
}

bool UFightSubsystem::ThrowGrenade()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Protagonist || !Protagonist->IsDirectMode() || Bridge->GetSpeed() == 0)
	{
		return false;
	}
	const colony::Entity Pawn = Protagonist->GetControlled();
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Pawn);
	if (!View || View->downed || View->dead || Bridge->GetSteps() <= LastFireStep || Bridge->GetSim()->explosives().throwReadyIn(Pawn) > 0)
	{
		return false;
	}
	const colony::DefId Item = GetGrenadeChoice();
	if (!Item.valid() || !Bridge->GetDefs())
	{
		return false;
	}
	const std::string ItemName = Bridge->GetDefs()->get(Item).defName();
	// Third person and locked on: at the target (the sim aims at the ground under it as it stands at the release).
	const AProtagonistPawn* Body = Protagonist->GetBody();
	const colony::Entity Focus = Protagonist->GetFocusTarget();
	if (Body && !Body->IsFirstPerson() && Focus != colony::kNoEntity && Bridge->GetCurrentSnapshot().find(Focus))
	{
		Bridge->Submit(colony::ThrowCommand{Pawn, ItemName, Focus, 0.0f, 0.0f, true});
		LastFireStep = Bridge->GetSteps();
		return true;
	}
	float X = 0.0f;
	float Y = 0.0f;
	if (!GrenadeAimSim(*Bridge, Pawn, X, Y))
	{
		return false;
	}
	Bridge->Submit(colony::ThrowCommand{Pawn, ItemName, colony::kNoEntity, X, Y, true});
	LastFireStep = Bridge->GetSteps();
	return true;
}

void UFightSubsystem::DrawThrowPath()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	USpellGuideSubsystem* Guides = GetWorld()->GetSubsystem<USpellGuideSubsystem>();
	if ((!bAimingGrenade && !bAimingLob) || !Bridge || !Bridge->GetSim() || !Protagonist || !Protagonist->IsDirectMode() || !Guides)
	{
		return;
	}
	const colony::Entity Pawn = Protagonist->GetControlled();
	const colony::Snapshot& Now = Bridge->GetCurrentSnapshot();
	const colony::ThingView* View = Now.find(Pawn);
	if (!View || View->downed || View->dead)
	{
		return;
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	// The way it goes is the sim's own (the same launch, the same steps, on past every bounce), so nothing here can differ from the throw.
	colony::ThrowPath Way;
	float Radius = 0.0f;
	bool bWay = false;
	if (bAimingGrenade)
	{
		const colony::DefId Item = GetGrenadeChoice();
		float X = 0.0f;
		float Y = 0.0f;
		bool bAt = false;
		// Locked on in third person it goes at them, as ThrowGrenade does.
		const AProtagonistPawn* Body = Protagonist->GetBody();
		const colony::Entity Focus = Protagonist->GetFocusTarget();
		const colony::ThingView* Locked = Body && !Body->IsFirstPerson() && Focus != colony::kNoEntity ? Now.find(Focus) : nullptr;
		if (Locked)
		{
			X = Locked->x;
			Y = Locked->y;
			bAt = true;
		}
		else if (Item.valid())
		{
			bAt = GrenadeAimSim(*Bridge, Pawn, X, Y);
		}
		bWay = bAt && Item.valid() && Sim.explosives().throwPath(Pawn, Item, X, Y, Way);
		Radius = bWay ? Sim.explosives().blastRadius(Item) : 0.0f;
	}
	else
	{
		FVector Aim;
		if (ComputeAimPoint(Aim))
		{
			const FVector At = (Aim - Bridge->GetWorldOrigin()) / 100.0;
			bWay = Sim.combat().lobPath(Pawn, static_cast<float>(At.X), static_cast<float>(At.Y), static_cast<float>(At.Z), Way);
			Radius = bWay ? Sim.combat().lobRadius(View->weapon) : 0.0f;
		}
	}
	if (!bWay || Way.points.size() < 2)
	{
		return;
	}
	// Drawn from the hand or the barrel as they are on screen; the shift is gone by a third of the way.
	const FVector First = FightSimToWorldUnits(*Bridge, Way.points.front().x, Way.points.front().y, Way.points.front().z);
	FVector From = First;
	if (bAimingLob)
	{
		FindDrawnMuzzle(Pawn, From);
	}
	else if (const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
	{
		const ASimPawnActor* Actor = Pawns->FindPawn(Pawn);
		const USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
		if (Mesh && Mesh->GetBoneIndex(TEXT("hand_r")) != INDEX_NONE)
		{
			From = Mesh->GetSocketLocation(TEXT("hand_r"));
		}
	}
	const FVector Shift = From - First;
	FSpellGuide Guide;
	Guide.Look = ESpellLook::Throw;
	Guide.WideCm = 9.0f;
	Guide.bReaches = Way.reaches || Way.pawn;
	const int32 Count = static_cast<int32>(Way.points.size());
	Guide.Line.Reserve(Count);
	for (int32 I = 0; I < Count; ++I)
	{
		const double Left = FMath::Max(0.0, 1.0 - 3.0 * static_cast<double>(I) / static_cast<double>(Count - 1));
		const FVector Point = FightSimToWorldUnits(*Bridge, Way.points[I].x, Way.points[I].y, Way.points[I].z) + Shift * Left;
		// Lying still until its fuse runs out: nothing more to draw.
		if (Guide.Line.IsEmpty() || FVector::DistSquared(Guide.Line.Last(), Point) > 4.0)
		{
			Guide.Line.Add(Point);
		}
	}
	if (Way.lands)
	{
		Guide.At = FightSimToWorldUnits(*Bridge, Way.x, Way.y, Sim.map().heightAt(Way.x, Way.y, colony::Map::footLevel(Sim.map().levelNear(Way.x, Way.y, Way.z, View->level))));
		Guide.RadiusCm = 100.0f * Radius;
		if (Way.pawn)
		{
			Guide.Target = FightSimToWorldUnits(*Bridge, Way.x, Way.y, Way.z);
			Guide.TargetCm = 60.0f;
		}
	}
	Guides->Draw(TEXT("ThrowPath"), Guide);
	++GrenadeArcFrames;
}

// ---------------------------------------------------------------------------
// Debug view and HUD.

void UFightSubsystem::SetShowHitboxes(bool bShow)
{
	GFightHitboxes.AsVariable()->Set(bShow ? 1 : 0, ECVF_SetByCode);
}

bool UFightSubsystem::IsShowingHitboxes() const
{
	return GFightHitboxes.GetValueOnGameThread() != 0;
}

void UFightSubsystem::DrawHitboxes()
{
	HitboxesDrawn = 0;
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!IsShowingHitboxes() || !Bridge || !Bridge->GetSim())
	{
		return;
	}
	UWorld* World = GetWorld();
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(World, 0);
	const FVector CameraLocation = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;
	std::vector<colony::HitboxView> Boxes;
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		FVector Drawn;
		if (View.category != colony::ThingCategory::Pawn || !Bridge->GetBlendedLocation(View.id, Drawn) || FVector::Dist(Drawn, CameraLocation) > 7000.0)
		{
			continue;
		}
		if (!Bridge->GetSim()->combat().hitboxesOf(View.id, Boxes))
		{
			continue;
		}
		// The sim's hitboxes are where the pawn is after the newest step; the body is drawn between two steps.
		const FVector Offset = FVector(Drawn.X, Drawn.Y, 0.0) - FVector(Bridge->SimToWorld(View.x, View.y, View.level).X, Bridge->SimToWorld(View.x, View.y, View.level).Y, 0.0);
		for (const colony::HitboxView& H : Boxes)
		{
			const FColor Color = FLinearColor::MakeFromHSV8(static_cast<uint8>((H.part * 37) % 256), 230, 255).ToFColor(true);
			const FVector A = FightSimToWorldUnits(*Bridge, H.ax, H.ay, H.az) + Offset;
			if (H.box)
			{
				const FQuat Rotation(FVector::UpVector, FMath::Atan2(H.forwardY, H.forwardX));
				DrawDebugBox(World, A, FVector(H.bx, H.by, H.bz) * 100.0, Rotation, Color, false, -1.0f, SDPG_Foreground, 1.0f);
			}
			else
			{
				const FVector B = FightSimToWorldUnits(*Bridge, H.bx, H.by, H.bz) + Offset;
				const FVector Axis = B - A;
				const double Length = Axis.Size();
				const FQuat Rotation = Length > 0.01 ? FQuat::FindBetweenNormals(FVector::UpVector, Axis / Length) : FQuat::Identity;
				DrawDebugCapsule(World, (A + B) * 0.5, Length * 0.5 + H.radius * 100.0, H.radius * 100.0, Rotation, Color, false, -1.0f, SDPG_Foreground, 1.0f);
			}
			++HitboxesDrawn;
		}
	}
}

void UFightSubsystem::DrawHud()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Protagonist || !Protagonist->IsDirectMode())
	{
		return;
	}
	const ImGui::FScopedContext ScopedContext;
	if (!ScopedContext)
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	if (Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
	ColonyHud::ApplyFrameStyle(Scale);
	const float Margin = 12.0f * Scale;
	const colony::Sim& Sim = *Bridge->GetSim();
	const colony::Entity Pawn = Protagonist->GetControlled();
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Pawn);

	// F12 Unstuck: a countdown in the middle of the screen (docs/design/earthworks.md).
	if (Protagonist->IsUnstucking())
	{
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.62f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowBgAlpha(0.6f);
		if (ImGui::Begin("##Unstuck", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
				ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs))
		{
			const float Left = Protagonist->GetUnstuckSecondsLeft();
			ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("Getting unstuck in %d..."), FMath::CeilToInt32(Left))));
			ImGui::ProgressBar(1.0f - Left / 5.0f, ImVec2(220.0f * Scale, 6.0f * Scale), "");
		}
		ImGui::End();
	}

	// The gun, bottom middle: its rounds and keys, grenades, bleeding and what else is carried. Bare fists with nothing else
	// to say draw no box at all (sneed 2026-11-25: the "Fists / Left mouse punch / E picks up a gun" strip is gone).
	const ImGuiWindowFlags PanelFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
	const UWeaponDrawSubsystem* Weapons = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
	const bool bGun = View && View->weapon.valid() && Bridge->GetDefs() && Bridge->GetDefs()->get(View->weapon).has("verbs");
	const bool bMeleeWeapon = View && !bGun && View->weapon.valid() && Bridge->GetDefs();
	const FString Slots = View && Weapons ? Weapons->DescribeCarried(*View) : FString();
	const bool bBleeding = View && View->patchZone < 0 && !View->downed && !View->dead && Sim.health().worstBleedingZone(Pawn) >= 0;
	// The abilities' bar stands at the foot of the screen; everything else down there goes above it (docs/design/abilities.md).
	const UAbilitySubsystem* Abilities = GetWorld()->GetSubsystem<UAbilitySubsystem>();
	const float BarRoom = Abilities ? Abilities->GetBarRoom() : 0.0f;
	const bool bGunBox = View && !Protagonist->IsBuildUiOpen() && (bGun || bMeleeWeapon || EquipMessageSeconds > 0.0f || View->grenades > 0 || View->patchZone >= 0 || bBleeding || !Slots.IsEmpty());
	// Riding a drone: its keys instead of the gun's (sneed 2026-12-03, aircraft.md).
	// On a horse, or in a seat where it shoots its own gun, the gun's box stays and the riding keys go above it (riding.md).
	const bool bRides = View && RideDraw::Rides(*View);
	const bool bRiding = bRides && !RideDraw::HasGunUp(*GetWorld(), *Bridge, *View);
	const bool bMachineGun = bRides && View->riding != 0 && View->rideSeat == 0 && !Sim.riding().shootsOwnGun(View->id);
	if (bRides && !Protagonist->IsBuildUiOpen())
	{
		const float RideLift = bRiding || !bGunBox ? 0.0f : 90.0f * Scale;  // over the gun's box
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y - Margin - RideLift - BarRoom), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
		ImGui::SetNextWindowBgAlpha(0.6f);
		if (ImGui::Begin("##FightRide", nullptr, PanelFlags))
		{
			const auto KeyOf = [](ERim3DAction Action) { return Rim3DKeys::GetKeyLabel(Action); };
			if (!bMachineGun)
			{
				const colony::DefDatabase& RideDefs = *Bridge->GetDefs();
				std::string Name = "vehicle";
				if (const colony::ThingView* Beast = View->mount != colony::kNoEntity ? Bridge->GetCurrentSnapshot().find(View->mount) : nullptr)
				{
					Name = RideDefs.get(Beast->def).label();
				}
				for (const colony::AircraftView& Air : Bridge->GetCurrentSnapshot().aircraft)
				{
					if (View->riding != 0 && Air.id == View->riding)
					{
						Name = RideDefs.get(Air.def).label();
					}
				}
				ImGui::TextUnformatted(Name.c_str());
				if (View->riding != 0 && View->rideSeat > 0)
				{
					ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("riding along   %s get off"), *KeyOf(ERim3DAction::Dismount))));
				}
				else
				{
					ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("WASD %s   %s %s   %s get off"), View->mount != colony::kNoEntity ? TEXT("ride") : TEXT("drive"),
						*KeyOf(ERim3DAction::Sprint), View->mount != colony::kNoEntity ? TEXT("gallop") : TEXT("boost"), *KeyOf(ERim3DAction::Dismount))));
				}
				if (View->mount != colony::kNoEntity)
				{
					ImGui::ProgressBar(View->rideWind, ImVec2(160.0f * Scale, 6.0f * Scale), "");  // its breath for a gallop
				}
			}
			else
			{
				ImGui::TextUnformatted("skyrider minigun");
				ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("Left mouse fire   hold right mouse: steer and aim   WASD move   %s up   %s down"),
					*KeyOf(ERim3DAction::FlyUp), *KeyOf(ERim3DAction::FlyDown))));
				ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("%s boost   %s get off"), *KeyOf(ERim3DAction::Sprint), *KeyOf(ERim3DAction::Dismount))));
			}
		}
		ImGui::End();
	}
	if (bGunBox && !bRiding)
	{
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y - Margin - BarRoom), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
		ImGui::SetNextWindowBgAlpha(0.6f);
		if (ImGui::Begin("##FightGun", nullptr, PanelFlags))
		{
			if (bGun)
			{
				const FString Label = UTF8_TO_TCHAR(Bridge->GetDefs()->get(View->weapon).label().c_str());
				if (View->magazineSize > 0)
				{
					// A launcher's own store (docs/design/launcher-ammo.md): the number beside it, red once it is spent.
					if (View->ammoHolds > 0)
					{
						const FTCHARToUTF8 Ammo(*FString::Printf(TEXT("%s   %d of %d left%s"), *Label, View->ammoLeft, View->ammoHolds, View->reloading ? TEXT("   reloading") : TEXT("")));
						if (View->ammoLeft <= 0)
						{
							ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.3f, 1.0f), "%s", Ammo.Get());
						}
						else
						{
							ImGui::TextUnformatted(Ammo.Get());
						}
					}
					else
					{
						FightText(FString::Printf(TEXT("%s   %d / %d%s"), *Label, View->rounds, View->magazineSize, View->reloading ? TEXT("   reloading") : TEXT("")));
					}
					DrawShotStore(*View, Scale);
					if (View->ammoHolds > 0 && View->ammoLeft <= 0)
					{
						const colony::DefId Crate = Sim.combat().ammoOf(View->weapon);
						const FString CrateName = Crate.valid() ? FString(UTF8_TO_TCHAR(Bridge->GetDefs()->get(Crate).label().c_str())) : FString(TEXT("ammo"));
						ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("Empty: %s beside a crate of %ss loads it"), *Rim3DKeys::GetKeyLabel(ERim3DAction::Reload), *CrateName)));
					}
					ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("Left mouse fire   %s reload   C crouch   Z lie down"), *Rim3DKeys::GetKeyLabel(ERim3DAction::Reload))));
				}
				else
				{
					FightText(Label);
					DrawShotStore(*View, Scale);
					if (Bridge->GetDefs()->get(View->weapon).number("charge.drawSeconds", 0.0) > 0.0)
					{
						// A bow (bows.md "The player's controls"): nothing is drawn until the button is held.
						ImGui::TextUnformatted("Hold left mouse draw, let go loose   R let down   C crouch   Z lie down");
					}
					else
					{
						ImGui::TextUnformatted("Left mouse fire   C crouch   Z lie down");
					}
				}
			}
			else if (bMeleeWeapon)
			{
				FightText(UTF8_TO_TCHAR(Bridge->GetDefs()->get(View->weapon).label().c_str()));
				if (Bridge->GetCurrentSnapshot().souls)
				{
					// Elden Ring style melee (souls-combat.md).
					// The keys as they are bound now (a fixed "T roll" here was wrong: the wheel click rolls, T locks on).
					const auto KeyOf = [](ERim3DAction Action) { return Rim3DKeys::GetKeyLabel(Action); };
					FightText(FString::Printf(TEXT("Click attack   Hold %s: charge a heavy, let go to strike   %s guard   %s thrust   %s roll   %s lock on"),
						*KeyOf(ERim3DAction::Attack), *KeyOf(ERim3DAction::AimBlock), *KeyOf(ERim3DAction::Thrust), *KeyOf(ERim3DAction::RollDash), *KeyOf(ERim3DAction::EndFocus)));
					FightText(FString::Printf(TEXT("%s or %s, then attack: running or jump attack   Attack a reeling foe or one from behind: critical hit"),
						*KeyOf(ERim3DAction::Sprint), *KeyOf(ERim3DAction::Jump)));
				}
				else
				{
					ImGui::TextUnformatted("Left mouse swing   Right mouse block   C crouch   Z lie down");
				}
			}
			else if (EquipMessageSeconds > 0.0f)
			{
				ImGui::TextUnformatted("No gun within reach");
			}
			// Grenades on the belt (sneed 2026-11-19): the kind G throws, how many, and the keys.
			if (View->grenades > 0 && Bridge->GetDefs())
			{
				const colony::DefId Item = GetGrenadeChoice();
				if (Item.valid())
				{
					const int32 Count = Sim.explosives().count(Pawn, Item);
					const bool bKinds = Sim.explosives().stacks(Pawn).size() > 1;
					const FString Line = FString::Printf(TEXT("%s x%d   %s throw (hold to aim)%s%s"), UTF8_TO_TCHAR(Bridge->GetDefs()->get(Item).label().c_str()), Count,
						*Rim3DKeys::GetKeyLabel(ERim3DAction::Grenade), bKinds ? TEXT("   ") : TEXT(""),
						bKinds ? *FString::Printf(TEXT("hold and %s next kind"), *Rim3DKeys::GetKeyLabel(ERim3DAction::NextGrenade)) : TEXT(""));
					if (View->throwReadyIn > 0)
					{
						ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "%s", TCHAR_TO_UTF8(*Line));
					}
					else
					{
						ImGui::TextUnformatted(TCHAR_TO_UTF8(*Line));
					}
				}
			}
			// Bleeding: the key that patches it (body-health.md part B), or how long the patching still takes.
			if (View->patchZone >= 0)
			{
				ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Patching...  %.1f s", static_cast<float>(View->patchStepsLeft) / static_cast<float>(colony::kStepsPerRealSecondAt1x));
			}
			else if (bBleeding)
			{
				ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.3f, 1.0f), "%s", TCHAR_TO_UTF8(*FString::Printf(TEXT("Bleeding   %s patch the wound"), *Rim3DKeys::GetKeyLabel(ERim3DAction::Patch))));
			}
			if (!Slots.IsEmpty())
			{
				FightText(Slots);
			}
			GunBoxTop = ImGui::GetWindowPos().y;
			GunBoxFrame = GFrameCounter;
		}
		ImGui::End();
	}

	// A flash of red lines round the crosshair when a shot of yours hits someone.
	if (HitMarkerSeconds > 0.0f)
	{
		const ImVec2 Centre(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.5f);
		ImDrawList* Draw = ImGui::GetForegroundDrawList();
		const ImU32 Red = IM_COL32(255, 60, 50, 235);
		const float Near = 12.0f * Scale;
		const float Far = 22.0f * Scale;
		for (const float SX : {-1.0f, 1.0f})
		{
			for (const float SY : {-1.0f, 1.0f})
			{
				Draw->AddLine(ImVec2(Centre.x + SX * Near, Centre.y + SY * Near), ImVec2(Centre.x + SX * Far, Centre.y + SY * Far), Red, 2.5f);
			}
		}
	}
	DrawDamageNumbers(Scale);
	DrawAllyMarks(Scale);
	DrawAlertMarks(Scale);
	LovinHearts::Draw(GetWorld(), *Bridge, Scale);
	(void)Sim;
	++HudFramesDrawn;
}

void UFightSubsystem::AddDamageNumber(const FFightTracer& Tracer, bool bArmour, bool bOnMe, bool bStructure)
{
	if (GFightDamageNumbers.GetValueOnGameThread() == 0)
	{
		return;
	}
	// A little to the side at random so a burst's numbers don't sit on each other.
	const FVector Jitter(Random.FRandRange(-8.0f, 8.0f), Random.FRandRange(-8.0f, 8.0f), Random.FRandRange(0.0f, 10.0f));
	// A hit on you has no place in the world to float over that you could see (in first person it is behind the camera):
	// it shows under the crosshair, and `At` is its offset there in 1080p pixels.
	DamageNumbers.Add({bOnMe ? FVector(Random.FRandRange(-70.0f, 70.0f), Random.FRandRange(0.0f, 24.0f), 0.0f) : Tracer.End + Jitter, Tracer.Amount, 0.0f, bArmour, Tracer.Stopped, bOnMe, bStructure});
	DamageNumberLog.Add(FString::Printf(TEXT("%s%s%s%.0f"), bOnMe ? TEXT("me:") : TEXT(""), bStructure ? TEXT("structure:") : TEXT(""), bArmour ? TEXT("stopped:") : TEXT(""), FMath::Max(Tracer.Amount, Tracer.Stopped)));
	DamageNumbersOnMe += bOnMe ? 1 : 0;
	if (DamageNumbers.Num() > 24)
	{
		DamageNumbers.RemoveAt(0);
	}
	++DamageNumbersShown;
}

void UFightSubsystem::FlushBlastNumbers()
{
	if (BlastHurt.IsEmpty())
	{
		return;
	}
	const USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (GFightDamageNumbers.GetValueOnGameThread() != 0 && Bridge)
	{
		for (const TPair<uint32, float>& Hurt : BlastHurt)
		{
			const colony::Entity Pawn = static_cast<colony::Entity>(Hurt.Key);
			FVector At;
			if (const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Pawn) : nullptr)
			{
				// Over the chest of a standing body, a little over one lying down (the blast throws many).
				At = Actor->GetActorLocation() + FVector(0.0, 0.0, (Actor->IsRagdoll() ? 40.0 : 130.0) * Actor->GetBodyScale());
			}
			else if (!Bridge->GetBlendedLocation(Pawn, At))
			{
				continue;
			}
			const FVector Jitter(Random.FRandRange(-10.0f, 10.0f), Random.FRandRange(-10.0f, 10.0f), Random.FRandRange(0.0f, 12.0f));
			DamageNumbers.Add({At + Jitter, Hurt.Value, 0.0f, false, 0.0f, false});
			DamageNumberLog.Add(FString::Printf(TEXT("blast:%.0f"), Hurt.Value));
			++DamageNumbersShown;
			++BlastNumbersShown;
		}
		while (DamageNumbers.Num() > 40)
		{
			DamageNumbers.RemoveAt(0);
		}
	}
	BlastHurt.Reset();
}

// Those who came to help (docs/design/allies.md): a blue arrowhead over each, white-edged so it reads on any ground, with
// their faction's name when they are near. One lying down has a hollow one: it is waiting for its people, or for you.
void UFightSubsystem::DrawAllyMarks(float Scale)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim || !PC || !PC->PlayerCameraManager)
	{
		return;
	}
	constexpr float NameWithinCm = 2500.0f;
	constexpr float SmallestAtCm = 8000.0f;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	ImFont* Font = ImGui::GetFont();
	const std::vector<std::string>& Factions = Sim->raids().state().factions;
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (!View.ally || View.dead || View.category != colony::ThingCategory::Pawn)
		{
			continue;
		}
		const FVector Head = FightSimToWorldUnits(*Bridge, View.x, View.y, View.z + (View.downed ? 0.7f : 2.0f));
		FVector2D Screen;
		if (!PC->ProjectWorldLocationToScreen(Head, Screen, true))
		{
			continue;
		}
		const float Away = static_cast<float>(FVector::Dist(Eye, Head));
		const float Size = FMath::Lerp(11.0f, 6.0f, FMath::Clamp(Away / SmallestAtCm, 0.0f, 1.0f)) * Scale;
		const ImVec2 Tip(Viewport->Pos.x + static_cast<float>(Screen.X), Viewport->Pos.y + static_cast<float>(Screen.Y));
		const ImVec2 Left(Tip.x - Size, Tip.y - Size * 1.2f);
		const ImVec2 Right(Tip.x + Size, Tip.y - Size * 1.2f);
		const ImU32 Blue = IM_COL32(70, 165, 255, 240);
		if (!View.downed)
		{
			Draw->AddTriangleFilled(Tip, Left, Right, Blue);
		}
		Draw->AddTriangle(Tip, Left, Right, View.downed ? Blue : IM_COL32(255, 255, 255, 230), 1.6f * Scale);
		++AllyMarksDrawn;
		// RaidState: a faction's id is its place in the list + 2.
		if (Away > NameWithinCm || View.faction < 2 || View.faction - 2 >= Factions.size())
		{
			continue;
		}
		const colony::Def* Faction = Sim->defs().find("Factions", Factions[View.faction - 2]);
		if (!Faction)
		{
			continue;
		}
		const std::string Name = Faction->label();
		const float TextSize = ImGui::GetFontSize() * 0.85f;
		const ImVec2 Extent = Font->CalcTextSizeA(TextSize, FLT_MAX, 0.0f, Name.c_str());
		const ImVec2 At(Tip.x - Extent.x * 0.5f, Left.y - Extent.y - 2.0f * Scale);
		Draw->AddText(Font, TextSize, ImVec2(At.x + 1.0f, At.y + 1.0f), IM_COL32(0, 0, 0, 210), Name.c_str());
		Draw->AddText(Font, TextSize, At, IM_COL32(170, 215, 255, 255), Name.c_str());
	}
}

// Stealth marks (docs/design/stealth.md): a yellow "?" over an enemy that is suspicious, a red "!" for a moment when
// one is alerted. Nothing over one that is unaware, or over your own side.
void UFightSubsystem::DrawAlertMarks(float Scale)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!Bridge || !PC)
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	ImFont* Font = ImGui::GetFont();
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (View.category != colony::ThingCategory::Pawn || !View.fighting || View.faction == 1 || View.ally || View.dead || View.downed)
		{
			continue;
		}
		const float* Flash = AlertFlash.Find(entt::to_integral(View.id));
		const bool bSuspicious = View.alert == 1;
		if (!Flash && !bSuspicious)
		{
			continue;
		}
		// Just above the head: 1.85 m over the ground it stands on (the mark is drawn upward from there).
		const FVector Head = FightSimToWorldUnits(*Bridge, View.x, View.y, View.z + 1.85f);
		FVector2D Screen;
		if (!PC->ProjectWorldLocationToScreen(Head, Screen, true))
		{
			continue;
		}
		const float T = Flash ? *Flash / FightAlertFlashSeconds : 0.0f;
		// The "!" pops in big and fades over its last third; the "?" stays as long as the enemy is unsure.
		const float Size = ImGui::GetFontSize() * (Flash ? (T < 0.1f ? 3.4f - T * 8.0f : 2.6f) : 2.2f);
		const float Alpha = Flash ? (T < 0.66f ? 1.0f : 1.0f - (T - 0.66f) / 0.34f) : 1.0f;
		const char* Text = Flash ? "!" : "?";
		const ImVec2 Extent = Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, Text);
		const ImVec2 At(Viewport->Pos.x + static_cast<float>(Screen.X) - Extent.x * 0.5f, Viewport->Pos.y + static_cast<float>(Screen.Y) - Extent.y);
		const ImU32 Colour = Flash ? IM_COL32(255, 60, 50, static_cast<int>(255 * Alpha)) : IM_COL32(255, 215, 60, 255);
		const ImU32 Shadow = IM_COL32(0, 0, 0, static_cast<int>(220 * Alpha));
		Draw->AddText(Font, Size, ImVec2(At.x + 2.0f * Scale, At.y + 2.0f * Scale), Shadow, Text);
		Draw->AddText(Font, Size, At, Colour, Text);
		++AlertMarksDrawn;
	}
}

void UFightSubsystem::DrawDamageNumbers(float Scale)
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!PC || DamageNumbers.IsEmpty())
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	ImFont* Font = ImGui::GetFont();
	for (const FFightDamageNumber& Number : DamageNumbers)
	{
		FVector2D Screen;
		if (Number.bOnMe)
		{
			Screen = FVector2D(Viewport->Size.x * 0.5f + Number.At.X * Scale, Viewport->Size.y * 0.64f + Number.At.Y * Scale);
		}
		else if (!PC->ProjectWorldLocationToScreen(Number.At, Screen, true))
		{
			continue;
		}
		const float T = Number.Age / FightDamageNumberSeconds;
		// Pops a little bigger at first, rises about 50 px and fades over the last half.
		const float Size = ImGui::GetFontSize() * (T < 0.1f ? 1.9f - T * 4.0f : 1.5f) * (Number.Amount >= 15.0f ? 1.2f : 1.0f);
		const float Alpha = T < 0.5f ? 1.0f : 1.0f - (T - 0.5f) / 0.5f;
		// A blow a guard, a shield or armour stopped shows the damage it would have done (sneed 2026-11-29: not "blocked"),
		// in the steel blue of a turned blow; what got through, if more, wins.
		const FString Text = FString::Printf(TEXT("%.0f"), FMath::Max(Number.bArmour ? FMath::Max(Number.Amount, Number.Stopped) : Number.Amount, 0.0f));
		const FTCHARToUTF8 Utf8(*Text);
		const ImVec2 Extent = Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get());
		const ImVec2 At(Viewport->Pos.x + static_cast<float>(Screen.X) - Extent.x * 0.5f, Viewport->Pos.y + static_cast<float>(Screen.Y) - Extent.y - 50.0f * Scale * T);
		const ImU32 Colour = Number.bOnMe ? IM_COL32(255, 70, 60, static_cast<int>(255 * Alpha))
			: Number.bStructure ? IM_COL32(235, 160, 95, static_cast<int>(255 * Alpha))
			: Number.bArmour ? IM_COL32(170, 200, 255, static_cast<int>(255 * Alpha))
			: (Number.Amount >= 15.0f ? IM_COL32(255, 210, 60, static_cast<int>(255 * Alpha)) : IM_COL32(255, 255, 255, static_cast<int>(255 * Alpha)));
		const ImU32 Shadow = IM_COL32(0, 0, 0, static_cast<int>(200 * Alpha));
		Draw->AddText(Font, Size, ImVec2(At.x + 2.0f, At.y + 2.0f), Shadow, Utf8.Get());
		Draw->AddText(Font, Size, At, Colour, Utf8.Get());
	}
}
