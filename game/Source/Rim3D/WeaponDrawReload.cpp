// Reloads as drawn (docs/design/reloading.md). The sim says when a pawn reloads and how much of it is done; this plays the
// gun's own steps over that time (GunReloads.h): its loose parts move on it, the other hand goes to the gun's marked points,
// a magazine leaves and comes back in the hand, an empty one falls to the ground, and the body plays a captured reload,
// timed so its hand is where the gun's is. A pump or a bolt is worked the same way after each shot. A part of
// UWeaponDrawSubsystem.

#include "WeaponDrawSubsystem.h"

#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#include "GunRangeSubsystem.h"
#include "GunReloads.h"
#include "HoldDraw.h"
#include "PawnActor.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Snapshot.h"

namespace
{
	TAutoConsoleVariable<int32> GWeaponReloads(TEXT("Weapons.Reloads"), 1,
		TEXT("1 draws a reload's moving parts and hands (docs/design/reloading.md), 0 only the body's motion."), ECVF_Default);
	TAutoConsoleVariable<int32> GWeaponReloadRide(TEXT("Weapons.ReloadRide"), 1,
		TEXT("1 has the gun ride in the hand of the captured reload, 0 keeps it at its own place on the body through a reload."), ECVF_Default);

	/** Beyond this the parts, the hand and the sounds of a reload are not worth drawing (cm). */
	constexpr double WeaponReloadFarCm = 4500.0;
	/** Steps of game time in a second (docs/architecture.md). */
	constexpr float WeaponReloadStepsPerSecond = 30.0f;
	/** The share of the sim's reload after which a magazine is in: Rules.json `reloading.magazineIn`, keep them the same. */
	constexpr float WeaponReloadMagazineIn = 0.65f;
	/** After a shot the bolt waits this long, then is worked within this share of the time to the next one. */
	constexpr float WeaponReloadCycleWait = 0.1f;
	constexpr float WeaponReloadCycleShare = 0.85f;
	/** A magazine is out of sight at the pouch between these shares of the time there. */
	constexpr float WeaponReloadStowed = 0.42f;
	constexpr float WeaponReloadDrawn = 0.58f;
	constexpr int32 WeaponDroppedMost = 24;
	constexpr float WeaponDroppedSeconds = 40.0f;

	/** The seconds of a plan at which its last magazine is in; below 0 if it has none (rounds go in one by one). */
	float WeaponReloadInAt(const GunReloads::FPlan& Plan)
	{
		float At = -1.0f;
		for (const GunReloads::FBodyKey& Key : Plan.Body)
		{
			At = Key.Mark == TEXT("in") ? Key.At : At;
		}
		return At;
	}

	const TCHAR* WeaponDropSurface(const FString& Step)
	{
		return Step == TEXT("Stone") ? TEXT("Concrete") : Step == TEXT("Wood") ? TEXT("Wood") : Step == TEXT("Steel") ? TEXT("Metal")
			: Step == TEXT("Sand") ? TEXT("Sand") : Step == TEXT("Water") ? TEXT("Splash") : TEXT("Dirt");
	}
}

void UWeaponDrawSubsystem::StopReloadDraw(FReloadDraw& Draw)
{
	for (const TWeakObjectPtr<UStaticMeshComponent>& Part : Draw.Parts)
	{
		if (Part.IsValid())
		{
			Part->DestroyComponent();
		}
	}
	Draw.Parts.Reset();
	if (Draw.bParts && Draw.Component.IsValid() && Draw.WholeBody.IsValid())
	{
		Draw.Component->SetStaticMesh(Draw.WholeBody.Get());
	}
	Draw.bParts = false;
	Draw.bOn = false;
	Draw.bCycle = false;
	Draw.bRide = false;
	Draw.bDropped = false;
	Draw.BodyClip.Reset();
}

// The reload's clock and what it looks like now. Before the weapon is placed: PinWeapon puts the hands where this says.
void UWeaponDrawSubsystem::UpdateReloadDraw(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, const FVector& GripAt)
{
	FReloadDraw& Draw = Pawn.Reload;
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
	const int32 ShotsNew = Pawn.ShotsSeen - Draw.ShotsDrawn;
	Draw.ShotsDrawn = Pawn.ShotsSeen;
	if (Draw.bOn && Draw.Weapon != View.weapon.value)
	{
		StopReloadDraw(Draw);
	}
	const bool bCan = Defs && View.weapon.valid() && !View.downed && !View.dead && !Actor.IsRagdoll();
	const bool bReload = bCan && View.reloading && View.reloadTotal > 0;
	const bool bWasReload = Draw.bOn && !Draw.bCycle;
	if (!bReload && (bWasReload || !bCan))
	{
		StopReloadDraw(Draw);
	}
	if (!bReload && !Draw.bOn && ShotsNew <= 0)
	{
		return;
	}
	const colony::Def& Def = Defs->get(View.weapon);
	const float Speed = static_cast<float>(FMath::Max(Bridge->GetSpeed(), 0));
	const FString DefName = UTF8_TO_TCHAR(Def.defName().c_str());
	if (bReload && !bWasReload)
	{
		StopReloadDraw(Draw);
		Draw.Gun = GunReloads::Find(DefName);
		Draw.Weapon = View.weapon.value;
		Draw.bOn = true;
		Draw.bRanDry = View.reloadEmpty;
		Draw.Plan = Draw.Gun ? (View.reloadEmpty ? &Draw.Gun->Empty : &Draw.Gun->Tactical) : nullptr;
		Draw.Steps.Reset();
		Draw.Seconds = static_cast<float>(View.reloadTotal) / WeaponReloadStepsPerSecond;
		if (Draw.Plan)
		{
			GunReloads::Expand(*Draw.Plan, (View.reloadTarget > 0 ? View.reloadTarget : View.magazineSize) - View.rounds, Draw.Steps, Draw.Seconds);
		}
		Draw.Share = FMath::Clamp(1.0f - static_cast<float>(View.reloadLeft) / static_cast<float>(View.reloadTotal), 0.0f, 1.0f);
		Draw.Time = -1.0f;
		// The gun rides the captured motion's hand, except where that hand works the bolt itself (the gun then stays at its
		// place, held by the other), and except a heavy gun or a tube (`reloadHeld`), whose far points the other hand can't
		// reach from there (PR 737, 2026-12-29: hands up to 55 cm short), and a gun this body has once failed to reach so.
		Draw.bRide = GWeaponReloadRide.GetValueOnGameThread() != 0 && Draw.Gun && !Def.flag("reloadHeld") && Draw.NoRide != View.weapon.value &&
			!GunReloads::UsesBoltHand(*Draw.Gun, Draw.Steps);
		Draw.Places.Reset();
		if (Draw.Gun)
		{
			GunReloads::HandPlaces(*Draw.Gun, Draw.Steps, GripAt, Draw.Places);
		}
		++ReloadsDrawn;
		if (!Draw.Gun)
		{
			if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
			{
				Sounds->PlayCue(TEXT("Gun_Reload"), Actor.GetActorLocation());
			}
		}
	}
	else if (!bReload && ShotsNew > 0 && bCan && View.rounds > 0)
	{
		const GunReloads::FGun* Gun = GunReloads::Find(DefName);
		if (Gun && Gun->Cycle.IsValid())
		{
			StopReloadDraw(Draw);
			Draw.Gun = Gun;
			Draw.Weapon = View.weapon.value;
			Draw.bOn = Draw.bCycle = true;
			Draw.bRanDry = false;
			Draw.Plan = &Gun->Cycle;
			GunReloads::Expand(Gun->Cycle, 1, Draw.Steps, Draw.Seconds);
			Draw.Time = -WeaponReloadCycleWait;
			const float Gap = static_cast<float>(View.shotReadyIn) / WeaponReloadStepsPerSecond * WeaponReloadCycleShare - WeaponReloadCycleWait;
			Draw.CycleRate = Gap > 0.05f ? FMath::Max(1.0f, Draw.Seconds / Gap) : 1.0f;
		}
	}
	if (!Draw.bOn)
	{
		return;
	}

	const float Before = Draw.Time;
	if (Draw.bCycle)
	{
		Draw.Time += FrameDelta * Speed * Draw.CycleRate;
		if (Draw.Time >= Draw.Seconds)
		{
			StopReloadDraw(Draw);
			return;
		}
	}
	else
	{
		// The sim's share moves in steps: run on between them, never far from it.
		const float Total = static_cast<float>(View.reloadTotal);
		const float Sim = 1.0f - static_cast<float>(View.reloadLeft) / Total;
		Draw.Share = FMath::Clamp(Draw.Share + FrameDelta * Speed * WeaponReloadStepsPerSecond / Total, Sim - 2.0f / Total, Sim + 2.0f / Total);
		const float Share = FMath::Clamp(Draw.Share, 0.0f, 1.0f);
		const float InAt = Draw.Plan ? WeaponReloadInAt(*Draw.Plan) : -1.0f;
		// A magazine is seen to go in as the sim counts its rounds.
		Draw.Time = InAt <= 0.0f || InAt >= Draw.Seconds ? Share * Draw.Seconds
			: Share < WeaponReloadMagazineIn ? Share / WeaponReloadMagazineIn * InAt
			: InAt + (Share - WeaponReloadMagazineIn) / (1.0f - WeaponReloadMagazineIn) * (Draw.Seconds - InAt);
		// The body: a captured reload for this kind of gun, or the one a man lying down makes.
		const bool bProne = View.stance == colony::Stance::Prone;
		const FString Family = bProne ? FString(TEXT("Prone")) : FString(UTF8_TO_TCHAR(Def.text("reloadFamily").c_str()));
		if (const GunReloads::FBody* Body = GunReloads::FindBody(Family))
		{
			static const GunReloads::FPlan NoPlan;
			Draw.BodyClip = HoldDraw::LoadClip(Body->Clip);
			Draw.BodyClipTime = GunReloads::BodyTime(*Body, Draw.Plan ? *Draw.Plan : NoPlan, Draw.Time, Draw.Seconds);
		}
	}
	if (!Draw.Gun)
	{
		Draw.Pose = GunReloads::FPose();
		Draw.Pose.HandAt = GripAt;
		return;
	}
	GunReloads::Evaluate(*Draw.Gun, Draw.Steps, Draw.bRanDry, FMath::Max(Draw.Time, 0.0f), GripAt, Draw.Pose);

	// What is heard of it, where the gun is.
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const bool bNear = Player && Player->PlayerCameraManager && FVector::Dist(Player->PlayerCameraManager->GetCameraLocation(), Actor.GetActorLocation()) < WeaponReloadFarCm;
	if (Sounds && bNear && Draw.Time > Before)
	{
		float Start = 0.0f;
		for (const GunReloads::FStep& Step : Draw.Steps)
		{
			if (Start > Draw.Time)
			{
				break;
			}
			const auto Crossed = [&Draw, Before, Start](float At) { return Start + At > Before && Start + At <= Draw.Time; };
			if (Draw.Gun->Clips.IsValidIndex(Step.Clip))
			{
				for (const GunReloads::FSound& Sound : Draw.Gun->Clips[Step.Clip].Sounds)
				{
					if (Crossed(Sound.At))
					{
						Sounds->PlayCue(Sound.Cue, Actor.GetActorLocation() + FVector(0.0, 0.0, 30.0));
						++ReloadSoundsPlayed;
					}
				}
			}
			if (Step.Hand == GunReloads::EHand::Away && Crossed(Step.Seconds * 0.5f))
			{
				Sounds->PlayCue(TEXT("AG_Mag_Pouch"), Actor.GetActorLocation());
			}
			Start += Step.Seconds;
		}
	}
}

// The gun in its pieces, once it is at its place this frame: the body without its loose parts, and each part where the
// motion has it.
void UWeaponDrawSubsystem::DrawReloadParts(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, FDisplayed& Shown, const FGunRangeGun* Art, bool bVisible)
{
	FReloadDraw& Draw = Pawn.Reload;
	UStaticMeshComponent* Component = Shown.Component.Get();
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const bool bNear = Player && Player->PlayerCameraManager && FVector::Dist(Player->PlayerCameraManager->GetCameraLocation(), Actor.GetActorLocation()) < WeaponReloadFarCm;
	UGunRangeSubsystem* Range = GetWorld()->GetSubsystem<UGunRangeSubsystem>();
	if (!Draw.bOn || !Draw.Gun || !Art || !Component || !Range || !bNear || GWeaponReloads.GetValueOnGameThread() == 0 || (Draw.bCycle && Draw.Time < 0.0f))
	{
		return;
	}
	if (!Draw.bParts)
	{
		UStaticMesh* Core = Range->FindMesh(Art->ArtName, TEXT("RL_Core"));
		if (!Core)
		{
			return;  // its art step has not been run since the parts were cut
		}
		Draw.Component = Component;
		Draw.WholeBody = Component->GetStaticMesh();
		Component->SetStaticMesh(Core);
		Draw.Parts.SetNum(Draw.Gun->Parts.Num());
		for (int32 I = 0; I < Draw.Gun->Parts.Num(); ++I)
		{
			if (UStaticMesh* Mesh = Range->FindMesh(Art->ArtName, FString::Printf(TEXT("RL_%s_P"), *Draw.Gun->Parts[I])))
			{
				UStaticMeshComponent* Part = MakeComponent(Actor, Mesh);
				Part->SetCastShadow(true);
				Part->AttachToComponent(Component, FAttachmentTransformRules::KeepRelativeTransform);
				Draw.Parts[I] = Part;
			}
		}
		Draw.bParts = true;
		++ReloadsInParts;
	}
	// The gun's ordinary loose parts give way to those; its trigger and turning barrels stay.
	for (int32 P = 0; P < Shown.Parts.Num() && P < Shown.PartDefs.Num(); ++P)
	{
		const FString& Name = Art->Parts.IsValidIndex(Shown.PartDefs[P]) ? Art->Parts[Shown.PartDefs[P]].Name : FString();
		if (Shown.Parts[P].IsValid() && Name != TEXT("trigger") && Name != TEXT("barrels"))
		{
			Shown.Parts[P]->SetVisibility(false);
		}
	}

	// At the pouch what the hand took goes with it and what it brings comes with it; an empty magazine is let fall.
	const GunReloads::FPose& Pose = Draw.Pose;
	const bool bAway = Draw.Steps.IsValidIndex(Pose.Step) && Draw.Steps[Pose.Step].Hand == GunReloads::EHand::Away;
	const GunReloads::FClip* Taken = bAway && Pose.Step > 0 && Draw.Gun->Clips.IsValidIndex(Draw.Steps[Pose.Step - 1].Clip) ? &Draw.Gun->Clips[Draw.Steps[Pose.Step - 1].Clip] : nullptr;
	const GunReloads::FClip* Brought = bAway && Draw.Steps.IsValidIndex(Pose.Step + 1) && Draw.Gun->Clips.IsValidIndex(Draw.Steps[Pose.Step + 1].Clip) ? &Draw.Gun->Clips[Draw.Steps[Pose.Step + 1].Clip] : nullptr;
	FVector Palm = Pose.HandAt;
	if (bAway)
	{
		FTransform Fist;
		if (const USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor); Mesh && HoldDraw::FistFrame(Mesh, false, Fist))
		{
			Palm = Component->GetComponentTransform().InverseTransformPosition(Fist.GetLocation());
		}
	}
	const bool bDrops = bAway && Draw.bRanDry && Taken && !Draw.Gun->Drop.IsEmpty();
	for (int32 I = 0; I < Draw.Parts.Num() && I < Pose.Parts.Num(); ++I)
	{
		UStaticMeshComponent* Part = Draw.Parts[I].Get();
		if (!Part)
		{
			continue;
		}
		FTransform Place = Pose.Parts[I].Pose;
		bool bThere = Pose.Parts[I].bShown;
		if (bAway && GunReloads::IsCarried(Draw.Gun->Parts[I]))
		{
			const GunReloads::FTrack* Out = Taken ? Taken->Parts.Find(I) : nullptr;
			const GunReloads::FTrack* In = Brought ? Brought->Parts.Find(I) : nullptr;
			if (In && Pose.StepShare > 0.5f)
			{
				Place = Shown.bInView ? FTransform(In->TurnAt(0.0f), In->PlaceAt(0.0f)) * ViewGun.Carry : FTransform(In->TurnAt(0.0f), In->PlaceAt(0.0f) + Palm - Pose.HandAt);
				bThere = Pose.StepShare >= WeaponReloadDrawn && In->ShownAt(0.0f);
			}
			else if (Out)
			{
				if (bDrops && !Draw.bDropped && bThere && bVisible && Draw.Gun->Parts[I].StartsWith(TEXT("Magazine")))
				{
					DropMagazine(Actor, View, *Part, Draw.Gun->Drop);
					Draw.bDropped = true;
				}
				if (Shown.bInView)
				{
					Place = Place * ViewGun.Carry;
				}
				else
				{
					Place.AddToTranslation(Palm - Pose.HandAt);
				}
				bThere = bThere && !bDrops && Pose.StepShare < WeaponReloadStowed;
			}
		}
		Part->SetRelativeTransform(Place);
		Part->SetVisibility(bVisible && bThere);
	}
}

void UWeaponDrawSubsystem::DropMagazine(ASimPawnActor& Actor, const colony::ThingView& View, const UStaticMeshComponent& From, const FString& Kind)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !From.GetStaticMesh())
	{
		return;
	}
	if (DroppedMagazines.Num() >= WeaponDroppedMost)
	{
		if (UStaticMeshComponent* Oldest = DroppedMagazines[0].Component.Get())
		{
			Oldest->DestroyComponent();
		}
		DroppedMagazines.RemoveAt(0);
	}
	const FTransform At = From.GetComponentTransform();
	const FBox Box = From.GetStaticMesh()->GetBoundingBox();
	UStaticMeshComponent* Fallen = MakeComponent(Actor, From.GetStaticMesh());
	Fallen->SetCastShadow(true);
	// Its own thing in the world from here on: it doesn't follow the pawn.
	Fallen->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Fallen->SetWorldTransform(At);
	FDroppedMagazine& Drop = DroppedMagazines.AddDefaulted_GetRef();
	Drop.Component = Fallen;
	Drop.Kind = Kind;
	Drop.Level = View.level;
	Drop.Middle = Box.GetCenter();
	Drop.Turn = At.GetRotation();
	Drop.Position = At.TransformPosition(Drop.Middle);
	Drop.Scale = At.GetScale3D().X;
	const FVector Half = Box.GetExtent() * Drop.Scale;
	Drop.HalfThick = static_cast<float>(FMath::Min3(Half.X, Half.Y, Half.Z));
	Drop.ThinAxis = Half.X <= Half.Y && Half.X <= Half.Z ? FVector::ForwardVector : Half.Y <= Half.Z ? FVector::RightVector : FVector::UpVector;
	Drop.Velocity = Actor.GetActorForwardVector() * 25.0 + FVector(0.0, 0.0, -40.0);
	Drop.Spin = Drop.Turn.GetAxisY() * 2.2;
	// The floor under it: what stands there, else the land.
	Drop.Floor = Bridge->SimToWorld(View.x, View.y, View.level).Z;
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(WeaponDroppedMagazine), false, &Actor);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Drop.Position, Drop.Position - FVector(0.0, 0.0, 300.0), ECC_WorldStatic, Query))
	{
		Drop.Floor = Hit.ImpactPoint.Z;
	}
	++MagazinesDropped;
}

void UWeaponDrawSubsystem::UpdateDroppedMagazines()
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const float Dt = Bridge && Bridge->GetSpeed() > 0 ? FMath::Min(FrameDelta, 0.05f) : 0.0f;
	for (int32 I = DroppedMagazines.Num() - 1; I >= 0; --I)
	{
		FDroppedMagazine& Drop = DroppedMagazines[I];
		UStaticMeshComponent* Fallen = Drop.Component.Get();
		Drop.Age += Dt;
		if (!Fallen || Drop.Age > WeaponDroppedSeconds)
		{
			if (Fallen)
			{
				Fallen->DestroyComponent();
			}
			DroppedMagazines.RemoveAt(I);
			continue;
		}
		if (Drop.bRest || Dt <= 0.0f)
		{
			continue;
		}
		Drop.Velocity.Z -= 980.0 * Dt;
		Drop.Position += Drop.Velocity * Dt;
		Drop.Turn = (FQuat::MakeFromRotationVector(Drop.Spin * Dt) * Drop.Turn).GetNormalized();
		if (Drop.Position.Z <= Drop.Floor + Drop.HalfThick)
		{
			if (!Drop.bLanded)
			{
				Drop.bLanded = true;
				if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
				{
					Sounds->PlayCue(FString::Printf(TEXT("AG_MagDrop_%s_%s"), *Drop.Kind, WeaponDropSurface(Sounds->SurfaceAt(Drop.Position, Drop.Level))), Drop.Position);
				}
			}
			Drop.Position.Z = Drop.Floor + Drop.HalfThick;
			Drop.Velocity = FVector(Drop.Velocity.X * 0.5, Drop.Velocity.Y * 0.5, FMath::Abs(Drop.Velocity.Z) * 0.22);
			Drop.Spin *= 0.4;
			// Falls over onto its flat side.
			const FVector Thin = Drop.Turn.RotateVector(Drop.ThinAxis);
			const FVector Up = Thin.Z < 0.0 ? -FVector::UpVector : FVector::UpVector;
			Drop.Turn = (FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Thin, Up), 0.55) * Drop.Turn).GetNormalized();
			if (Drop.Velocity.Size() < 18.0)
			{
				Drop.Turn = (FQuat::FindBetweenNormals(Drop.Turn.RotateVector(Drop.ThinAxis), Up) * Drop.Turn).GetNormalized();
				Drop.bRest = true;
			}
		}
		Fallen->SetWorldTransform(FTransform(Drop.Turn, Drop.Position - Drop.Turn.RotateVector(Drop.Middle * Drop.Scale), FVector(Drop.Scale)));
	}
}
