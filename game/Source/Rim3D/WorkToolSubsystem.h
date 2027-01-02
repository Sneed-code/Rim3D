#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include <string>

#include "WorkToolSubsystem.generated.h"

class ASimPawnActor;
class UAnimSequence;
class UMaterialInterface;
class UMeshComponent;
class UPointLightComponent;
class USimSubsystem;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

namespace colony
{
	struct ThingView;
	struct WorkMotion;
}

/**
 * Work in the hands (docs/design/work-tools.md, sneed 2026-11-30; felling first 2026-11-20). Cosmetic only. A pawn the
 * snapshot shows at work (`atWork`) on a tree, rock, frame or the ground plays a work clip on a loop in the action slot
 * (ASimPawnActor::SetWorkLoop), its own weapon holstered (UWeaponDrawSubsystem), with the tool in its right fist:
 * - felling a tree: a Mineaxe's axe side, its own melee weapon, or bare fists (punches) by `workTool`;
 * - mining: a Mineaxe's pick side (the head turned over), its melee weapon, or a stone picked up off the ground;
 * - building, deconstructing, a window or a floor: a hammer; crouched (the low hammering clip) for low things and the
 *   first half of a tall one, standing (the overhead clip) once a wall is past half (`workHigh`);
 * - fishing or strumming a ukulele for fun: the rod or the instrument, held the way its everyday motion plays it;
 * - earthworks: digging with a shovel; roofs: hammering overhead; dirt on the floor: sweeping with a broom;
 * - with a toolkit in the bag (`toolkitTool`, docs/design/work-tools.md "The toolkit"): the matching tool instead (a
 *   hammer, hacksaw, wrench, chisel or shovel on those jobs; the hatchet or hammer felling and mining without a Mineaxe),
 *   and at a bench, sowing, picking, tending or butchering the tool alone in the fist (HandTool: no clip, the everyday
 *   motion plays on).
 * Welding (the snapshot's `welding`: a metal frame past WorkTools `weldFrom`, repairing metal, or the toolkit's
 * blowtorch at a smithy): the blowtorch in the fist, a welding mask (WorkTools `weldingMask`) over the head with the worn
 * headgear hidden until it is done, sparks and a flickering blue-white light at the flame (USoundSubsystem hisses).
 * Building, digging and mining kick up dust (UBlastFxSubsystem::AddSurfaceImpact) every second or so.
 * Pulling grass, sowing and picking stay with the everyday motions (ASimPawnActor::PickEverydayMotion).
 * A Mineaxe is drawn from its def's `visual.mesh` (the Codex model) or its parts; a melee weapon from UWeaponDrawSubsystem's
 * mesh; the hammer, stone and old felling axe from `visual.parts` of the Rules def WorkTools.
 *
 * Console: Work.Tools (0 off), Work.ChopClip (0 the two-handed mocap chop A_ChopAxe, 1 Mixamo's horizontal axe swing),
 * Work.ChopRate, Work.MineRate, Work.BuildRate (clip speeds), Work.AxeRoll / Work.AxePitch / Work.AxeYaw (degrees, the
 * tool turned in the fist).
 */
UCLASS()
class RIM3D_API UWorkToolSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The model of a thing in people's hands (WorkTools.motionTools), or null while it isn't on this machine. */
	UStaticMesh* GetMotionMesh(const std::string& Name)
	{
		float TipCm = 0.0f;
		return MotionToolMesh(Name, TipCm);
	}

	/** Whether the snapshot puts this pawn in a work loop here (its hands on a tool, its weapon holstered). */
	static bool UsesWorkLoop(const colony::ThingView& View);

	/** Pawns drawn with a tool now, and work loops started (smoke tests). */
	int32 GetAxesShown() const { return AxesShown; }
	int32 GetChopsStarted() const { return ChopsStarted; }
	/** Welding masks put on, and puffs of work dust (smoke tests). */
	int32 GetMasksShown() const { return MasksShown; }
	int32 GetDustKicked() const { return DustKicked; }
	/** The tool component on a pawn's actor, if it is working with one. */
	UStaticMeshComponent* GetAxe(const ASimPawnActor* Actor) const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** What a pawn is doing with its hands. */
	enum class EWork : uint8
	{
		None,
		Fell,
		Mine,
		BuildLow,
		BuildHigh,
		Dig,
		Sweep,     // cleaning the floor with a broom (an everyday motion's own tool)
		Held,      // a pastime's own thing, no work (a fishing rod, a ukulele: WorkTools.motionTools with a `hold`)
		HandTool,  // a toolkit tool in the fist (a bench, sowing, picking, tending, butchering), no work clip of ours
	};
	static EWork WorkOf(const colony::ThingView& View);

	UStaticMesh* PartsMesh(const char* Path);
	/** The toolkit tool's mesh (WorkTools.toolkitTools.<Tool>.visual: the Codex model, else its parts), or null. */
	UStaticMesh* ToolkitMesh(uint8 Tool);
	UStaticMesh* ToolMesh(const colony::ThingView& View, EWork Work, bool& bFlip);
	UAnimSequence* ClipFor(const colony::ThingView& View, EWork Work, float& Rate);
	/** The motion-capture work motion the snapshot has the pawn in (docs/design/mocap-clips.md "In the game"), when its clip is
	 *  on this machine and it suits the tool in hand; Clip is set to it. Null: the older clips and grips. */
	const colony::WorkMotion* MotionFor(const colony::ThingView& View, EWork Work, UAnimSequence*& Clip);
	/** A tool only an everyday motion draws (WorkTools.motionTools: the broom), or one of the toolkit's, by name; TipCm is
	 *  how far its head reaches from the fist. */
	UStaticMesh* MotionToolMesh(const std::string& Name, float& TipCm, const char* Look = "visual");
	/** The rod or the instrument a pawn's everyday motion holds (ThingView::motionTool), put where the hands are; false while
	 *  it has none (sitting down to it, its clip or model not on this machine). */
	bool PlaceHeld(const ASimPawnActor& Actor, const colony::ThingView& View, UStaticMesh*& OutMesh, FTransform& Fist);
	/** What the other hand has beside it, a lighter or a mirror (MotionTakes `other`), put where that hand is. */
	void HoldOther(ASimPawnActor& Actor, const colony::ThingView& View, USkeletalMeshComponent& Mesh);
	/** A thing put in an actor's hand, its component made on first use. */
	void ShowInHand(TMap<TWeakObjectPtr<ASimPawnActor>, TWeakObjectPtr<UStaticMeshComponent>>& Things, ASimPawnActor& Actor, USkeletalMeshComponent& Mesh, const TCHAR* Bone,
		UStaticMesh* Shape, const FTransform& World);
	UAnimSequence* LoadClip(const FString& Path);

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> Solid;
	/** Meshes made from WorkTools' parts and loaded from item defs, by path or def. */
	UPROPERTY()
	TMap<FString, TObjectPtr<UStaticMesh>> Meshes;
	TSet<FString> MeshesTried;
	UPROPERTY()
	TMap<FString, TObjectPtr<UAnimSequence>> Clips;
	TSet<FString> ClipsTried;
	/** Per working pawn actor: its tool. Weak, so a pawn that goes away takes its tool with it. */
	TMap<TWeakObjectPtr<ASimPawnActor>, TWeakObjectPtr<UStaticMeshComponent>> Axes;
	/** How long each has had its tool in the hand (game seconds), and whether that is a long one: out of the belt or off the back, and
	 *  there again or onto the ground at the end (UCarriedThingsSubsystem). */
	enum class EAway : uint8 { Back, Eaten, Lies };  // how it leaves the hand: where it came from, swallowed, or let go of by the clip itself
	struct FTakenOut
	{
		double Since = 0.0;
		bool bLong = false;
		EAway Away = EAway::Back;
	};
	TMap<TWeakObjectPtr<ASimPawnActor>, FTakenOut> TakenOut;
	TMap<TWeakObjectPtr<ASimPawnActor>, FTakenOut> OthersOut;
	/** Away with what was in a hand: back where it came from, or dropped. */
	void PutAway(const TWeakObjectPtr<ASimPawnActor>& Actor, const TWeakObjectPtr<UStaticMeshComponent>& Held, const FTakenOut* Taken);
	/** What they have in the other hand, and who had it this tick. */
	TMap<TWeakObjectPtr<ASimPawnActor>, TWeakObjectPtr<UStaticMeshComponent>> Others;
	TSet<TWeakObjectPtr<ASimPawnActor>> WithOther;
	/** The end of a smoke somebody let go of: where it left the hand. */
	TMap<TWeakObjectPtr<ASimPawnActor>, FTransform> LetGo;
	/** Pawns playing a work loop last tick. */
	TSet<TWeakObjectPtr<ASimPawnActor>> Looped;
	/** A welder's kit (sneed 2026-12-07 "base work 2"): the welding mask over its head, the headgear hidden under it (shown
	 *  again after), the torch's flickering light and when the next sparks fly. */
	struct FWeldKit
	{
		TWeakObjectPtr<UStaticMeshComponent> Mask;
		TWeakObjectPtr<UPointLightComponent> Light;
		TArray<TWeakObjectPtr<UMeshComponent>> Hidden;
		double NextSpark = 0.0;
	};
	TMap<TWeakObjectPtr<ASimPawnActor>, FWeldKit> Welders;
	/** Per working pawn: when its work next kicks up dust (real seconds). */
	TMap<TWeakObjectPtr<ASimPawnActor>, double> NextDust;
	void UpdateWelder(ASimPawnActor& Actor, FWeldKit& Kit, const UStaticMeshComponent* Torch, double Now);
	void EndWelder(FWeldKit& Kit);
	void KickUpDust(ASimPawnActor& Actor, EWork Work, bool bWelding, double Now);
	UStaticMesh* MaskMesh();
	double StepSeconds = 0.0;  // of the game, this frame
	int32 MasksShown = 0;
	int32 DustKicked = 0;
	int32 AxesShown = 0;
	int32 ChopsStarted = 0;
};
