// Bows (docs/design/bows.md): the string, the nocked arrow and the draw, drawn over a bow model whose string and arrow
// are parts of their own (assets/guns.json "string" and "arrow"). Cosmetic: the sim decides when the arrow goes (its
// ShotFired) and when the next one is ready (its cooldown or reload); this only shows the hands doing it.
//
// - The model's own straight string is hidden; two pieces of it run from the limb tips to the nock instead.
// - Nocked and not drawn: the nock sits where the model has it, the string straight.
// - Drawn (aimed, the trigger held, or an AI aiming at its target): once the string hand comes to the string it hooks
//   it, and the nock follows the hand's first finger joints back toward the face, up to the bow's draw (the arrow's
//   point stays ahead of the grip); the arrow lies from the nock across the arrow shelf.
// - Loosed (the sim's ShotFired): the string snaps straight and shivers a moment, the nocked arrow is gone (the flying
//   one is UFightSubsystem's tracer model, starting at the nocked arrow's point).
// - The next arrow: hidden while the hand goes back for it, then in the string hand until the hand takes the string
//   (it never goes onto the string ahead of the fingers), over the sim's cooldown or reload.

#include "WeaponDrawSubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

#include "FightSubsystem.h"
#include "GunRangeSubsystem.h"
#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Hold.h"
#include "ColonySim/Snapshot.h"

namespace
{
	/** How fast the string hand takes the string (per second, 0 to 1) and lets it down without a shot. */
	constexpr float BowHookRate = 7.0f;
	constexpr float BowLetDownRate = 4.0f;
	/** A draw let down without a shot comes forward under control, slower than it was pulled (per second, 0 to 1). */
	constexpr float BowEaseForwardRate = 2.2f;
	/** Once the hand has the string, how long it takes to pull it back to full draw (seconds; the quickest bow's RimWorld
	 *  warmup is 0.675 s, the hand's reach takes the first 1/7 s). */
	constexpr float BowPullSeconds = 0.45f;
	/** The full draw comes to the right cheek, the string hand at the corner of the jaw (sneed 2026-12-03: "the right arm
	 *  should be held on the right, to the side, not over her head"): from the head bone, forward, right and down (cm at
	 *  body scale 1). The bow turns about its grip so its arrow runs from there through the grip. */
	constexpr float BowAnchorForwardCm = 7.0f;
	constexpr float BowAnchorRightCm = 7.0f;
	constexpr float BowAnchorDownCm = 3.0f;
	/** The drawing elbow: behind the wrist along the arrow and out to the side (cm). */
	constexpr float BowElbowBackCm = 28.0f;
	constexpr float BowElbowOutCm = 8.0f;
	/** The string hand reaches for the nock once it is this share of the arm's length from the shoulder. */
	constexpr double BowReachShare = 0.92;
	/** Set on the string, not pulling, the arm may straighten further to keep the fingers on the nock (sneed 2026-12-06:
	 *  "the hand has to be on the base of the arrow before I draw, not away from it"). */
	constexpr double BowSetReachShare = 0.98;
	/** The string hand takes the string when it comes this close to the nock's line (cm, body space) and no more than this
	 *  far in front of the string. */
	constexpr float BowHookReachCm = 32.0f;
	/** Set on the string and aimed but not pulling, the string is taken back at most this far to meet the hand (cm). */
	constexpr float BowSetMostDrawCm = 12.0f;
	constexpr float BowHookAheadCm = 15.0f;
	/** How far off the arrow's line the drawn nock may go sideways (cm): a hand drawing a little wide pulls it a little. */
	constexpr float BowSideSlackCm = 12.0f;
	/** The arrow's point never comes back past this far ahead of the grip (cm). */
	constexpr float BowPointAheadCm = 4.0f;
	/** The string's shiver after a shot: how long it lasts (seconds), how fast (per second) and how big (of the draw). */
	constexpr float BowShiverSeconds = 0.35f;
	constexpr float BowShiverHz = 11.0f;
	constexpr float BowShiverShare = 0.07f;
	/** The next arrow over the wait for it (0 to 1): hidden while the hand goes to the quiver, then in the string hand
	 *  until the hand takes the string. */
	constexpr float BowArrowInHandAt = 0.4f;
	/** After a shot the snapshot can still say loaded for a moment: the arrow stays gone at least this long (seconds). */
	constexpr float BowGoneAtLeast = 0.15f;
	// sneed 2026-12-07: "the arrow spawns (the end) in the hand and then the arm moves back to position (non draw) for the next
	// shot": the new arrow shows in the string hand this long after the loose (the flown one has left it by then), and the hand
	// rides forward along the arrow's line to the set point; once the bow is lowered the hand lets go of that hold at this rate.
	constexpr float BowArrowBackAfter = 0.06f;
	constexpr float BowHandBackFadeRate = 3.0f;

	bool BowFindPart(const FGunRangeGun& Art, const TArray<int32>& PartDefs, const TCHAR* Name, int32& Out)
	{
		for (int32 i = 0; i < PartDefs.Num(); ++i)
		{
			if (Art.Parts.IsValidIndex(PartDefs[i]) && Art.Parts[PartDefs[i]].Name.Equals(Name, ESearchCase::IgnoreCase))
			{
				Out = i;
				return true;
			}
		}
		return false;
	}

	UStaticMesh* BowPartMesh(const TArray<TWeakObjectPtr<UStaticMeshComponent>>& Parts, int32 Index)
	{
		const UStaticMeshComponent* Part = Parts.IsValidIndex(Index) ? Parts[Index].Get() : nullptr;
		return Part ? Part->GetStaticMesh() : nullptr;
	}

	/** The model's string at rest, from its mesh's box: the limb tips at its ends along X, the line through its middle. */
	void BowStringEnds(const FBox& Box, FVector& OutTop, FVector& OutBottom)
	{
		const FVector Mid = Box.GetCenter();
		OutTop = FVector(Box.Max.X, Mid.Y, Mid.Z);
		OutBottom = FVector(Box.Min.X, Mid.Y, Mid.Z);
	}

	/** One piece of string from A to B (body space): the model's whole string, stretched along its length and turned. */
	FTransform BowStringPiece(const FBox& Box, const FVector& A, const FVector& B)
	{
		const double Full = FMath::Max(1.0, Box.Max.X - Box.Min.X);
		const FVector Line = B - A;
		const double Length = Line.Size();
		const FVector Dir = Length > 0.01 ? Line / Length : FVector::ForwardVector;
		const FQuat Turn = FQuat::FindBetweenNormals(FVector::ForwardVector, Dir);
		const FVector Scale(Length / Full, 1.0, 1.0);
		// The mesh's middle onto the piece's middle.
		const FVector Location = (A + B) * 0.5 - Turn.RotateVector(Box.GetCenter() * Scale);
		return FTransform(Turn, Location, Scale);
	}

	/** Where the string hand holds the string (world): between its first and middle fingers' middle joints, else the hand. */
	bool BowStringHand(const USkeletalMeshComponent* Mesh, FVector& Out)
	{
		if (!Mesh)
		{
			return false;
		}
		const bool bIndex = Mesh->GetBoneIndex(TEXT("index_02_r")) != INDEX_NONE;
		const bool bMiddle = Mesh->GetBoneIndex(TEXT("middle_02_r")) != INDEX_NONE;
		if (bIndex && bMiddle)
		{
			Out = (Mesh->GetSocketLocation(TEXT("index_02_r")) + Mesh->GetSocketLocation(TEXT("middle_02_r"))) * 0.5;
			return true;
		}
		if (Mesh->GetBoneIndex(TEXT("hand_r")) != INDEX_NONE)
		{
			Out = Mesh->GetSocketLocation(TEXT("hand_r"));
			return true;
		}
		return false;
	}
}

void UWeaponDrawSubsystem::SetUpBow(ASimPawnActor& Actor, FDisplayed& Shown, const FGunRangeGun& Art)
{
	int32 StringPart = INDEX_NONE;
	int32 ArrowPart = INDEX_NONE;
	if (!BowFindPart(Art, Shown.PartDefs, TEXT("string"), StringPart) || !BowFindPart(Art, Shown.PartDefs, TEXT("arrow"), ArrowPart))
	{
		return;
	}
	UStaticMeshComponent* Body = Shown.Component.Get();
	UStaticMesh* StringMesh = BowPartMesh(Shown.Parts, StringPart);
	if (!Body || !StringMesh || !BowPartMesh(Shown.Parts, ArrowPart))
	{
		return;
	}
	Shown.bBow = true;
	Shown.BowStringPart = StringPart;
	Shown.BowArrowPart = ArrowPart;
	// The two drawn pieces: the string's own mesh, kept with the parts (so they show, hide and go with the bow).
	for (int32 i = 0; i < 2; ++i)
	{
		UStaticMeshComponent* Piece = MakeComponent(Actor, StringMesh);
		Piece->SetCastShadow(true);
		Piece->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform);
		Piece->SetRelativeTransform(FTransform::Identity);
		Shown.BowStrings[i] = Piece;
		Shown.Parts.Add(Piece);
	}
	++BowsMade;
}

FVector UWeaponDrawSubsystem::BowNockRest(const FDisplayed& Shown)
{
	const UStaticMesh* StringMesh = BowPartMesh(Shown.Parts, Shown.BowStringPart);
	const UStaticMesh* ArrowMesh = BowPartMesh(Shown.Parts, Shown.BowArrowPart);
	if (!StringMesh || !ArrowMesh)
	{
		return FVector::ZeroVector;
	}
	const FVector Along = ArrowMesh->GetBoundingBox().GetCenter();
	return FVector(Along.X, Along.Y, StringMesh->GetBoundingBox().GetCenter().Z);
}

bool UWeaponDrawSubsystem::IsBowDrawing(const colony::ThingView& View, bool bControlled) const
{
	if (!bControlled)
	{
		return View.fightTarget != colony::kNoEntity;
	}
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>();
	const bool bAimed = Protagonist && Protagonist->GetBody() && Protagonist->GetBody()->GetAimBlend() > 0.3f;
	const bool bHeld = Fight && (Fight->GetChargeHeld() >= 0.0f || Fight->IsScriptedBowDraw());
	return bAimed || bHeld;
}

bool UWeaponDrawSubsystem::IsBowPulling(const colony::ThingView& View, bool bControlled) const
{
	if (!bControlled)
	{
		return View.fightTarget != colony::kNoEntity;
	}
	const UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>();
	return Fight && (Fight->GetChargeHeld() >= 0.0f || Fight->IsScriptedBowDraw());
}

void UWeaponDrawSubsystem::UpdateBow(ASimPawnActor& Actor, const colony::ThingView& View, FDisplayed& Shown, bool bShow, bool bInHands, bool bControlled,
									 float Delta)
{
	UStaticMeshComponent* Body = Shown.Component.Get();
	UStaticMeshComponent* StringPart = Shown.Parts.IsValidIndex(Shown.BowStringPart) ? Shown.Parts[Shown.BowStringPart].Get() : nullptr;
	UStaticMeshComponent* Arrow = Shown.Parts.IsValidIndex(Shown.BowArrowPart) ? Shown.Parts[Shown.BowArrowPart].Get() : nullptr;
	UStaticMeshComponent* PieceTop = Shown.BowStrings[0].Get();
	UStaticMeshComponent* PieceBottom = Shown.BowStrings[1].Get();
	if (!Body || !StringPart || !Arrow || !PieceTop || !PieceBottom || !StringPart->GetStaticMesh() || !Arrow->GetStaticMesh())
	{
		return;
	}
	const FBox StringBox = StringPart->GetStaticMesh()->GetBoundingBox();
	const FBox ArrowBox = Arrow->GetStaticMesh()->GetBoundingBox();
	FVector Top, Bottom;
	BowStringEnds(StringBox, Top, Bottom);
	// The arrow lies along +Z (the bow's prep turns it so, codex_prep "xz-swap"), its nock on the string.
	const FVector NockRest(ArrowBox.GetCenter().X, ArrowBox.GetCenter().Y, StringBox.GetCenter().Z);
	const FVector ArrowNockLocal = NockRest;  // the arrow mesh is in the bow's frame: its nock is where it rests
	const double ArrowLength = FMath::Max(10.0, ArrowBox.Max.Z - NockRest.Z);
	const FVector Shelf(NockRest.X, NockRest.Y, 0.0);  // the arrow passes the grip here
	const double MaxDraw = FMath::Max(0.0, ArrowLength - (Shelf.Z - NockRest.Z) - BowPointAheadCm);

	// The shot: a new ShotFired from this pawn since the last frame.
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.0f;
	Shown.BowSinceShot += Delta;
	if (const float* Shot = LastShotAt.Find(entt::to_integral(View.id)); Shot && *Shot > Shown.BowLastShot)
	{
		if (Shown.BowLastShot >= 0.0f || Now - *Shot < 1.0f)
		{
			Shown.BowSinceShot = FMath::Max(0.0f, Now - *Shot);
			Shown.BowReleaseCm = Shown.BowDrawCm;
			Shown.BowHook = 0.0f;
			Shown.bBowHooked = false;
			Shown.BowHandBack = bInHands ? 1.0f : 0.0f;
			Shown.BowWaitMax = 0;
			++BowsLoosed;
		}
		Shown.BowLastShot = *Shot;
	}

	// Loaded: the sim's store has a shot in it (or, with no store, the gun is ready and not reloading).
	const bool bStore = View.shotStoreSize > 0;
	const bool bReadyNow = bStore ? View.shotStore > 0 && !View.reloading : !View.reloading && View.shotReadyIn <= 0;
	const bool bLoaded = bReadyNow && Shown.BowSinceShot >= BowGoneAtLeast;
	// How far along the wait for the next arrow is (0 just loosed, 1 ready).
	float Wait = 1.0f;
	if (!bLoaded)
	{
		if (bStore && View.refillSteps > 0 && View.refillLeft > 0)
		{
			Wait = 1.0f - static_cast<float>(View.refillLeft) / static_cast<float>(View.refillSteps);
		}
		else if (View.shotReadyIn > 0)
		{
			Shown.BowWaitMax = FMath::Max(Shown.BowWaitMax, View.shotReadyIn);
			Wait = 1.0f - static_cast<float>(View.shotReadyIn) / static_cast<float>(FMath::Max(1, Shown.BowWaitMax));
		}
		else
		{
			Wait = FMath::Clamp(Shown.BowSinceShot / 0.6f, 0.0f, 0.99f);
		}
	}
	else
	{
		Shown.BowWaitMax = 0;
	}

	Shown.BowWait = Wait;

	const USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
	// Drawing, the bow is turned about its grip so the arrow runs back to the right cheek, and the full draw ends there.
	double FullDraw = MaxDraw;
	const float AnchorW = bInHands && !Shown.bInView ? MeleePose::EaseInOut(Shown.BowHook) : 0.0f;
	if (AnchorW > 0.0f && Mesh && Mesh->GetBoneIndex(TEXT("head")) != INDEX_NONE)
	{
		const FVector Ahead = Actor.GetActorForwardVector().GetSafeNormal2D();
		const FVector Side = Actor.GetActorRightVector().GetSafeNormal2D();
		const double Scale = Actor.GetBodyScale();
		const FVector Anchor = Mesh->GetSocketLocation(TEXT("head")) + (Ahead * BowAnchorForwardCm + Side * BowAnchorRightCm - FVector::UpVector * BowAnchorDownCm) * Scale;
		const FTransform Was = Body->GetComponentTransform();
		const FVector GripW = Was.TransformPosition(Shelf);
		const FVector ArrowW = Was.TransformVectorNoScale(FVector::UpVector).GetSafeNormal();
		const FVector WantW = (GripW - Anchor).GetSafeNormal();
		if (!ArrowW.IsNearlyZero() && !WantW.IsNearlyZero() && FVector::Dist(GripW, Anchor) > 20.0)
		{
			const FQuat Turn = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(ArrowW, WantW), AnchorW);
			FTransform Turned = Was;
			Turned.SetRotation(Turn * Was.GetRotation());
			Turned.SetLocation(GripW + Turn.RotateVector(Was.GetLocation() - GripW));
			Body->SetWorldTransform(Turned);
			const FVector AnchorLocal = Turned.InverseTransformPosition(Anchor);
			FullDraw = FMath::Clamp(NockRest.Z - AnchorLocal.Z, 0.0, MaxDraw);
			++BowAnchorFrames;
		}
	}
	// The string hand, in the bow's space.
	const FTransform BodyWorld = Body->GetComponentTransform();
	FVector HandWorld = FVector::ZeroVector;
	const bool bHand = bInHands && BowStringHand(Mesh, HandWorld);
	if (Shown.bInView)
	{
		// First person: the hand is brought to the string as it is drawn, so the string is where it was last.
		FullDraw = FMath::Min(MaxDraw, ViewGun.Hold.draw);
		HandWorld = BodyWorld.TransformPosition(Shown.BowNock);
		Shown.BowHandBack = 0.0f;
	}
	const FVector Hand = bHand ? BodyWorld.InverseTransformPosition(HandWorld) : NockRest;

	// The draw: the hand hooks the string once it comes to it while drawing, and holds it until the shot or the let-down.
	// Loaded and in the hands, the arrow is on the string with the fingers on its nock whether or not the bow is aimed
	// (sneed 2026-12-10, second screenshot: shooting on the left button alone, the new arrow hung in the hand off the
	// string through the whole reload and after it, because the hand only took the string while aiming).
	const bool bDrawing = bShow && bInHands && bHand && bLoaded && !Actor.IsInWholeBodyClip();
	const double Behind = NockRest.Z - Hand.Z;
	const bool bNear = FVector2D(Hand.X - NockRest.X, Hand.Y - NockRest.Y).Size() < BowHookReachCm && Behind > -BowHookAheadCm;
	// Drawing, the string hand is brought to the nock (its reach below) and takes it, then pulls it back to full draw over
	// BowPullSeconds; the animated hand only had to come near (PC test 2026-12-02: the aim clip's hand went on past the
	// face to straight out behind the shoulder and the string was left short of it).
	// The hand never reaches for a point it can't get to (PC test 2026-12-02: reaching for the nock at rest from the hip
	// fell 17 to 21 cm short as the aim began): the string is taken at the first point back along the arrow's line within
	// the arm's reach, and pulled on from there.
	(void)bNear;
	Shown.bBowHooked = bDrawing;
	// Let go while still pulled back (a let-down, or the bow lowered mid-draw): the hand rides the string forward slowly.
	const float UnhookRate = Shown.BowPull > 0.05f ? BowEaseForwardRate * 1.5f : BowLetDownRate;
	Shown.BowHook = FMath::FInterpConstantTo(Shown.BowHook, Shown.bBowHooked ? 1.0f : 0.0f, Delta, Shown.bBowHooked ? BowHookRate : UnhookRate);
	// Set on the string while it is up; pulled back only while the trigger is held (an AI: while it aims).
	const bool bPulling = Shown.bBowHooked && Shown.BowHook > 0.95f && IsBowPulling(View, bControlled);
	// Nocked and drawn over the bow's draw time at the archer's attack speed (sneed 2026-12-03: "draw slowly over 0.7 s,
	// sped up by attack speed"); the hand's reach takes the first 1/7 s.
	float PullSeconds = BowPullSeconds;
	if (const USimSubsystem* PullBridge = BridgeSource.Get(); PullBridge && PullBridge->GetSim() && View.weapon.valid())
	{
		const float DrawSeconds = PullBridge->GetSim()->combat().bowDrawSeconds(View.id, View.weapon);
		PullSeconds = DrawSeconds > 0.0f ? FMath::Max(0.12f, DrawSeconds - 1.0f / BowHookRate) : BowPullSeconds;
	}
	Shown.BowPull = FMath::FInterpConstantTo(Shown.BowPull, bPulling ? 1.0f : 0.0f, Delta, bPulling ? 1.0f / PullSeconds : BowEaseForwardRate);
	// After a shot the hand keeps hold of its point while the draw eases forward (BowPull above), so it comes back from the
	// cheek to the set point with the new arrow; once the bow is lowered (loaded and not up) the hold fades.
	const bool bComingBack = bInHands && bHand && (!bLoaded || IsBowDrawing(View, bControlled) || Shown.bBowHooked);
	if (!bInHands)
	{
		Shown.BowHandBack = 0.0f;  // put away or swapped: the next bow starts with its hand free
	}
	else if (!bComingBack)
	{
		Shown.BowHandBack = FMath::FInterpConstantTo(Shown.BowHandBack, 0.0f, Delta, BowHandBackFadeRate);
	}
	if (Shown.bBowHooked && Shown.BowHook > 0.95f)
	{
		Shown.BowHandBack = 0.0f;  // the hand has the string: the hook drives it from here
	}
	if (!Shown.bBowHooked && Shown.BowHook <= 0.0f && Shown.BowHandBack <= 0.0f)
	{
		Shown.BowPull = 0.0f;
	}
	double ReachDraw = 0.0;
	if ((Shown.BowHook > 0.0f || Shown.BowHandBack > 0.0f) && bHand && Mesh && Mesh->GetBoneIndex(TEXT("upperarm_r")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("lowerarm_r")) != INDEX_NONE)
	{
		const FVector ShoulderR = Mesh->GetSocketLocation(TEXT("upperarm_r"));
		const FVector ElbowR = Mesh->GetSocketLocation(TEXT("lowerarm_r"));
		const FVector WristR = Mesh->GetSocketLocation(TEXT("hand_r"));
		const double ArmLength = FVector::Dist(ShoulderR, ElbowR) + FVector::Dist(ElbowR, WristR);
		const FVector FingersToWrist = WristR - HandWorld;
		ReachDraw = FullDraw;
		const double Share = bPulling || Shown.BowPull > 0.01f ? BowReachShare : BowSetReachShare;
		for (double Try = 0.0; Try <= FullDraw; Try += 1.0)
		{
			const FVector WristThere = BodyWorld.TransformPosition(NockRest - FVector(0.0, 0.0, Try)) + FingersToWrist;
			if (FVector::Dist(ShoulderR, WristThere) < ArmLength * Share)
			{
				ReachDraw = Try;
				break;
			}
		}
	}
	// Not aimed (the bow held ready, or the hand coming back after a shot): the string stays straight and the arrow sits
	// on it; the hand goes as near the nock as the arm reaches (PC test 2026-12-10: taking the string to the hand from the
	// ready pose drew it 16 to 21 cm). Aimed and set, never more than BowSetMostDrawCm before the click.
	if (Shown.bInView || !IsBowDrawing(View, bControlled))
	{
		ReachDraw = 0.0;
	}
	ReachDraw = FMath::Min(ReachDraw, static_cast<double>(BowSetMostDrawCm));
	// Set on the string but not pulling (sneed 2026-12-04: "undrawn until I click"): the fingers are on the nock, the
	// string taken only as far as the arm must come to hold it there (sneed 2026-12-06: "the hand has to be on the base
	// of the arrow before I draw"); the click pulls it back from there to the full draw.
	const double DrawNow = FMath::Max(ReachDraw, FullDraw * static_cast<double>(MeleePose::EaseInOut(Shown.BowPull)));
	const FVector Pulled = NockRest - FVector(0.0, 0.0, DrawNow);
	// Coming back from a shot with the next arrow: once the hand has ridden forward to the set point (the draw eased
	// off), the arrow goes onto the string there and the string comes to the fingers, while the reload runs out.
	const float BackLay = Shown.BowHandBack > 0.0f && bHand && (bLoaded || Shown.BowSinceShot >= BowArrowBackAfter)
		? MeleePose::EaseInOut(FMath::Clamp(1.0f - Shown.BowPull * 4.0f, 0.0f, 1.0f)) * MeleePose::EaseInOut(Shown.BowHandBack) : 0.0f;
	const float StringW = FMath::Max(MeleePose::EaseInOut(Shown.BowHook), BackLay);
	FVector Nock = FMath::Lerp(NockRest, Pulled, static_cast<double>(StringW));
	// Just loosed: straight again at once, then a shiver along the arrow's line.
	if (Shown.BowSinceShot < BowShiverSeconds)
	{
		const float T = Shown.BowSinceShot;
		const float Fade = 1.0f - T / BowShiverSeconds;
		Nock.Z += Shown.BowReleaseCm * BowShiverShare * Fade * Fade * FMath::Sin(T * BowShiverHz * UE_TWO_PI);
	}
	Shown.BowNock = Nock;
	Shown.BowDrawCm = static_cast<float>(FMath::Max(0.0, NockRest.Z - Nock.Z));

	// The string hand's reach: its fingers onto the nock, the elbow back along the arrow's line and a little out.
	if (UMakeHumanAnimInstance* HandAnim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
	{
		const float Reach = bHand && bInHands ? FMath::Max(MeleePose::EaseInOut(Shown.BowHook), MeleePose::EaseInOut(Shown.BowHandBack)) : 0.0f;
		if (Reach > 0.0f && Mesh->GetBoneIndex(TEXT("upperarm_r")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("upperarm_l")) != INDEX_NONE)
		{
			const FVector NockWorld = BodyWorld.TransformPosition(Pulled);  // where the string is taken (the drawn nock comes to it)
			FVector WristWorld = NockWorld + (Mesh->GetSocketLocation(TEXT("hand_r")) - HandWorld);
			if (!bPulling && Shown.BowPull <= 0.01f && Mesh->GetBoneIndex(TEXT("lowerarm_r")) != INDEX_NONE)
			{
				// Set, not pulling: the nock was brought back into the arm's reach above, so the hand holds it; never asked
				// for a point it can't get to.
				const FVector ShoulderAt = Mesh->GetSocketLocation(TEXT("upperarm_r"));
				const double Arm = (FVector::Dist(ShoulderAt, Mesh->GetSocketLocation(TEXT("lowerarm_r"))) +
					FVector::Dist(Mesh->GetSocketLocation(TEXT("lowerarm_r")), Mesh->GetSocketLocation(TEXT("hand_r")))) * BowSetReachShare;
				const FVector ToWrist = WristWorld - ShoulderAt;
				if (ToWrist.Size() > Arm)
				{
					WristWorld = ShoulderAt + ToWrist.GetSafeNormal() * Arm;
				}
			}
			const FVector Forward = BodyWorld.TransformVectorNoScale(FVector::UpVector).GetSafeNormal();
			const FVector Out = (Mesh->GetSocketLocation(TEXT("upperarm_r")) - Mesh->GetSocketLocation(TEXT("upperarm_l"))).GetSafeNormal();
			const FVector ElbowWorld = WristWorld - Forward * BowElbowBackCm + Out * BowElbowOutCm;
			const FTransform MeshWorld = Mesh->GetComponentTransform();
			HandAnim->SetRightHandReach(Reach, MeshWorld.InverseTransformPosition(WristWorld), MeshWorld.InverseTransformPosition(ElbowWorld));
			Shown.bBowReachSet = true;
		}
		else
		{
			// Fetching the next arrow (the Hold_Bow reload clip reaches back over the shoulder): the hand goes where the
			// clip takes it but never through the chest, and the elbow swings round it (sneed 2026-12-09: "make sure the
			// right arm doesn't go through the body"). Eased in and out so the arm never pops.
			const bool bFetching = bInHands && bHand && !bLoaded && Wait < 1.0f;
			Shown.BowClearW = FMath::FInterpConstantTo(Shown.BowClearW, bFetching ? 1.0f : 0.0f, Delta, 5.0f);
			if (Shown.BowClearW > 0.001f)
			{
				HandAnim->SetRightHandClear(MeleePose::EaseInOut(Shown.BowClearW));
				Shown.bBowReachSet = true;
			}
			else if (Shown.bBowReachSet)
			{
				HandAnim->SetRightHandReach(0.0f, FVector::ZeroVector, FVector::ZeroVector);
				Shown.bBowReachSet = false;
			}
		}
	}

	// The string: the model's straight one hidden, two pieces to the nock.
	StringPart->SetVisibility(false);
	PieceTop->SetRelativeTransform(BowStringPiece(StringBox, Top, Nock));
	PieceBottom->SetRelativeTransform(BowStringPiece(StringBox, Bottom, Nock));
	PieceTop->SetVisibility(bShow);
	PieceBottom->SetVisibility(bShow);

	// The arrow: nocked (from the nock across the shelf), in the string hand, or gone.
	uint8 ArrowShown = 0;
	FVector ArrowNock = Nock;
	FVector ArrowDir = (Shelf - Nock).GetSafeNormal();
	if (ArrowDir.IsNearlyZero())
	{
		ArrowDir = FVector::UpVector;
	}
	if (!bInHands)
	{
		ArrowShown = 0;  // slung or on its way: the arrows are in the quiver
	}
	else if (Shown.BowHandBack > 0.0f && bHand && (bLoaded || Shown.BowSinceShot >= BowArrowBackAfter))
	{
		// Coming back from the shot: the new arrow's nock end in the string hand, lying along the line to the shelf (the hand
		// rides that line forward), laid onto the string as the hand takes it.
		const float OnString = FMath::Pow(StringW, 4.0f);  // as below: never ahead of the fingers
		ArrowNock = FMath::Lerp(Hand, Nock, static_cast<double>(OnString));
		ArrowDir = (Shelf - ArrowNock).GetSafeNormal();
		if (ArrowDir.IsNearlyZero())
		{
			ArrowDir = FVector::UpVector;
		}
		ArrowShown = OnString >= 0.999f ? 1 : 2;
	}
	else if (bHand && (bLoaded || Wait >= BowArrowInHandAt))
	{
		// In the string hand from the quiver until it is loosed (sneed 2026-12-08: "the arrow still flows just before the
		// arm goes back to put it in position ... it's just in the hand the whole time until release"): held along the
		// forearm, and onto the string only as the hand takes the string, so it never goes ahead of the fingers.
		FVector ForeArm = FVector::ZeroVector;
		if (Mesh && Mesh->GetBoneIndex(TEXT("lowerarm_r")) != INDEX_NONE)
		{
			ForeArm = BodyWorld.InverseTransformVector(HandWorld - Mesh->GetSocketLocation(TEXT("lowerarm_r"))).GetSafeNormal();
		}
		const FVector HeldDir = ForeArm.IsNearlyZero() ? ArrowDir : ForeArm;
		// The hand itself is already carried to the string by its reach (weight EaseInOut(BowHook)), so the arrow rides
		// the fingers and only settles exactly onto the nock as the reach completes.
		const float Lay = bLoaded ? FMath::Pow(MeleePose::EaseInOut(Shown.BowHook), 4.0f) : 0.0f;
		ArrowNock = FMath::Lerp(Hand, Nock, static_cast<double>(Lay));
		ArrowDir = FMath::Lerp(HeldDir, ArrowDir, static_cast<double>(Lay)).GetSafeNormal();
		if (ArrowDir.IsNearlyZero())
		{
			ArrowDir = FVector::UpVector;
		}
		ArrowShown = Lay >= 0.999f ? 1 : 2;
	}
	else if (bLoaded)
	{
		ArrowShown = 1;  // no string hand to hold it (a body without one): nocked
	}
	if (Shown.bInView && ArrowShown != 0)
	{
		// The next arrow comes back in the hand to the string: there it is, once the hand is.
		ArrowNock = Nock;
		ArrowDir = (Shelf - Nock).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		ArrowShown = bLoaded || Wait > 0.8f ? 1 : 0;
	}
	Shown.BowArrowShown = ArrowShown;
	if (ArrowShown != 0)
	{
		const FQuat Turn = FQuat::FindBetweenNormals(FVector::UpVector, ArrowDir);
		Arrow->SetRelativeTransform(FTransform(Turn, ArrowNock - Turn.RotateVector(ArrowNockLocal)));
	}
	Arrow->SetVisibility(bShow && ArrowShown != 0);
	if (bShow && bInHands && Shown.BowHook > 0.5f)
	{
		++BowDrawFrames;
		BowMostDrawCm = FMath::Max(BowMostDrawCm, Shown.BowDrawCm);
	}
}

bool UWeaponDrawSubsystem::GetBowArrowTip(colony::Entity Pawn, FVector& OutTip) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::ThingView* View = Bridge ? Bridge->GetCurrentSnapshot().find(Pawn) : nullptr;
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	if (!View || !Found)
	{
		return false;
	}
	for (const FDisplayed& Shown : Found->Slots)
	{
		if (!Shown.bBow || Shown.Def != View->weapon || !Shown.Parts.IsValidIndex(Shown.BowArrowPart) || !Shown.Parts.IsValidIndex(Shown.BowStringPart))
		{
			continue;
		}
		const UStaticMeshComponent* Arrow = Shown.Parts[Shown.BowArrowPart].Get();
		const UStaticMeshComponent* String = Shown.Parts[Shown.BowStringPart].Get();
		const UStaticMeshComponent* Body = Shown.Component.Get();
		if (!Arrow || !String || !Body || !Arrow->GetStaticMesh() || !String->GetStaticMesh())
		{
			continue;
		}
		// The point at the far end along the arrow, wherever it lies now; a bow without one shown: as it was nocked.
		const FBox ArrowBox = Arrow->GetStaticMesh()->GetBoundingBox();
		const FVector TipLocal(ArrowBox.GetCenter().X, ArrowBox.GetCenter().Y, ArrowBox.Max.Z);
		OutTip = Arrow->GetComponentTransform().TransformPosition(TipLocal);
		return true;
	}
	return false;
}

bool UWeaponDrawSubsystem::GetBowState(colony::Entity Pawn, float& OutDrawCm, float& OutHook, int32& OutArrow) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::ThingView* View = Bridge ? Bridge->GetCurrentSnapshot().find(Pawn) : nullptr;
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	if (!View || !Found)
	{
		return false;
	}
	for (const FDisplayed& Shown : Found->Slots)
	{
		if (Shown.bBow && Shown.Def == View->weapon)
		{
			OutDrawCm = Shown.BowDrawCm;
			OutHook = Shown.BowHook;
			OutArrow = Shown.BowArrowShown;
			return true;
		}
	}
	return false;
}

float UWeaponDrawSubsystem::GetBowLean(colony::Entity Pawn) const
{
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	return Found ? Found->BowPitch * MeleePose::EaseInOut(Found->BowUp) : 0.0f;
}

FString UWeaponDrawSubsystem::DescribeBowString(colony::Entity Pawn) const
{
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	if (!Found)
	{
		return FString();
	}
	for (const FDisplayed& Shown : Found->Slots)
	{
		const UStaticMeshComponent* BowBody = Shown.Component.Get();
		if (!Shown.bBow || !BowBody || !BowBody->IsVisible())
		{
			continue;
		}
		FString Out = FString::Printf(TEXT("nock %s"), *Shown.BowNock.ToCompactString());
		FVector Fingers;
		const ASimPawnActor* Archer = Cast<ASimPawnActor>(BowBody->GetOwner());
		if (Archer && BowStringHand(HoldDraw::VisibleMesh(*Archer), Fingers))
		{
			Out += FString::Printf(TEXT(", string hand %.1f cm from the nock, reach %d"), FVector::Dist(Fingers, BowBody->GetComponentTransform().TransformPosition(Shown.BowNock)),
				Shown.bBowReachSet ? 1 : 0);
		}
		for (int32 i = 0; i < 2; ++i)
		{
			const UStaticMeshComponent* Piece = Shown.BowStrings[i].Get();
			if (!Piece)
			{
				Out += FString::Printf(TEXT(", piece %d missing"), i);
				continue;
			}
			const FTransform Rel = Piece->GetRelativeTransform();
			const FBox Local = Piece->GetStaticMesh() ? Piece->GetStaticMesh()->GetBoundingBox() : FBox(ForceInit);
			Out += FString::Printf(TEXT(", piece %d %s: %.1f cm long, middle %s, attached %d"), i, Piece->IsVisible() ? TEXT("shown") : TEXT("hidden"),
				(Local.Max.X - Local.Min.X) * Rel.GetScale3D().X, *Rel.TransformPosition(Local.GetCenter()).ToCompactString(), Piece->GetAttachParent() == BowBody ? 1 : 0);
		}
		return Out;
	}
	return FString();
}
