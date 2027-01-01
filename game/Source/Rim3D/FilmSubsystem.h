#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Film.h"
#include "ColonySim/TalkScene.h"

#include "FilmSubsystem.generated.h"

class ACameraActor;
class ASimPawnActor;
class UPointLightComponent;
class USceneComponent;
class USimSubsystem;
class USoundSubsystem;

/**
 * Plays a scene (docs/design/scenes.md, sneed 2026-12-24): a `Scenes` def of shots, lines, cues and tracks, filmed where it
 * happens, in the game's own room with the player's own character. colony::Film (Film.h) says what every moment looks like;
 * this shows it: the camera, black bars and subtitles, light, sound, dust, and the moving parts of a machine that isn't a pawn.
 *
 * It starts by itself when the main character uses a quest's thing whose def names a scene (`use.scene`), or when the player
 * takes a call of the story (EventType::StoryScene): that one is `loose` and plays wherever she stands. The game waits
 * while it plays, and nothing in the game depends on it being watched: the quest went on the moment the thing was used.
 * Space held skips it, Esc opens the menu over it. While it plays UProtagonistSubsystem::IsDirectMode and
 * UOverseerSubsystem::IsOverseerActive say no, as they do for fly mode, so keys and panels rest.
 *
 * Console: Scene.Play [name] plays one over the thing it belongs to, as often as wanted; Scene.Seek <seconds> jumps in it.
 */
UCLASS()
class RIM3D_API UFilmSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Whether a scene is on the screen of this world (false for null). */
	static bool IsFilming(const UWorld* World);
	bool IsPlaying() const { return bPlaying; }
	/** Whether this pawn holds a scene's thing in its hand now, so its weapon goes away meanwhile. */
	static bool HandsFull(const UWorld* World, colony::Entity Pawn);
	/** A talk (docs/design/scenes.md "Talks") is about to begin or under way: the player's body is the scene's, no key moves it. */
	bool HasBody() const { return bPlaying ? bTalk : NextIn >= 0.0f && bNextTalk; }
	/** Where the player's character is a step further on its way in, map metres. False when it doesn't walk. */
	bool WalkStep(FVector2D& Out);

	/** Plays a scene at a thing on the map being drawn, with the player's character as `Watcher`; a loose scene needs no thing.
	 *  False if it can't. */
	bool Play(const FString& Scene, colony::Entity Thing, colony::Entity Watcher);
	/** Plays a scene at the thing on this map that names it (any scene if empty). */
	bool PlayNamed(const FString& Scene);
	/** Jumps to a moment of the scene that plays. */
	void Seek(float ToSeconds);
	void Skip();

	/** For the smoke test and the console. */
	float GetSeconds() const { return Seconds; }
	float GetLength() const { return Film.seconds; }
	int32 GetShot() const { return View.shot; }
	int32 GetPartsDrawn() const { return Parts.Num(); }
	int32 GetLinesShown() const { return LinesShown; }
	int32 GetFinished() const { return Finished; }
	bool IsTalk() const { return bTalk; }
	/** Shots of the talk that plays (or played last) for which no clear view was found. */
	int32 GetUnsure() const { return Unsure; }
	int32 GetCast() const { return Cast.Num(); }
	float GetPlanMs() const { return PlanMs; }
	const colony::Film& GetFilm() const { return Film; }
	/** Whether the face the shot of this moment is about is in the picture with nothing of the world before it. */
	bool SeesItsFace() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FPart
	{
		FString Name;
		TObjectPtr<USceneComponent> Joint;
		bool bJaw = false;
		bool bHeld = false;  // hangs from the player's right hand
		// The tracks' names, made once.
		std::string Pitch;
		std::string Yaw;
		std::string Roll;
		std::string Rise;
		std::string Out;
		FVector Rest = FVector::ZeroVector;  // where the joint sits when nothing moves it
	};

	/** One of a talk's people. */
	struct FCast
	{
		std::string Key;
		colony::Entity Pawn = colony::kNoEntity;
		float Yaw = 0.0f;       // the way it faces, degrees
		bool bPlayer = false;
		bool bSeated = false;
		bool bTalking = false;
		FName Face;             // the feeling on it, none for its own
		float Amount = 1.0f;
	};

	void OnSimEvent(const colony::Event& Event);
	/** Who stands where (the sim said it), how tall they really are, and the film for that. False if it can't be played. */
	bool PlanTalk(const colony::Def& Def);
	/** Turns everybody to where they face, and reads where their faces are. */
	void MoveCast(float DeltaTime, bool bAtOnce);
	void DoTalkCue(const colony::FilmCue& Cue);
	FCast* FindCast(const std::string& Key);
	void Finish(bool bSkipped, bool bGiveBack);
	/** The room round the thing, which side has more room, and what stands in the camera's way (hidden while it plays). */
	void ReadRoom();
	/** The same for a loose scene: in front of the player, on the side with the most open ground. */
	void ReadGround();
	/** The middle of the player's right fist in the world, as HoldDraw::BladeFrame has it. False without a hand. */
	bool FindFist(FTransform& Out) const;
	void MakeStage();
	void MovePlayer(float DeltaTime);
	void DoCue(const colony::FilmCue& Cue);
	void ReachOut(float DeltaTime);
	void PlaySounds();
	void MoveParts();
	void MoveCamera();
	void Draw(float DeltaTime);
	ASimPawnActor* FindWatcher() const;
	FVector StageToWorld(const colony::FilmVec& At) const;
	colony::FilmVec WorldToStage(const FVector& World) const;

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	FDelegateHandle EventHandle;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> MachineLight;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> FillLight;
	TArray<FPart> Parts;  // owned by Holder

	colony::Film Film;
	colony::FilmStage Stage;
	colony::FilmPlaces Places;
	colony::FilmView View;
	TArray<colony::Entity> Hidden;
	FVector Origin = FVector::ZeroVector;
	FVector Ahead = FVector::ForwardVector;  // stage x
	FVector Side = FVector::RightVector;     // stage y
	bool bMirrored = false;
	bool bPlacesRead = false;

	bool bTalk = false;
	bool bWalking = false;
	FVector2D Mark = FVector2D::ZeroVector;
	TArray<FCast> Cast;
	colony::TalkRules Rules;
	int32 Unsure = 0;
	float PlanMs = 0.0f;
	float WalkLate = 0.0f;

	// Asked for by the sim's event, and begun behind a short dip to black, once the pawn stands where the sim put it.
	FString NextScene;
	bool bNextTalk = false;
	colony::Entity NextThing = colony::kNoEntity;
	colony::Entity NextWatcher = colony::kNoEntity;
	float NextIn = -1.0f;

	colony::Entity Thing = colony::kNoEntity;
	colony::Entity Watcher = colony::kNoEntity;
	bool bPlaying = false;
	float Seconds = 0.0f;
	float CuesTo = -1.0f;
	float HintLeft = 0.0f;
	float SkipHeld = 0.0f;
	bool bReaching = false;
	float Reach = 0.0f;
	bool bGrip = false;                       // the hand is shut round what hangs from it
	FVector FistMiss = FVector::ZeroVector;   // how far the wrist must go besides, for the fist to be where the scene has it
	const colony::FilmLine* LineNow = nullptr;
	int32 LinesShown = 0;
	int32 Finished = 0;
	int32 SpeedBefore = 1;
	int32 Generation = -1;
};
