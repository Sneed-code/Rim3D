#include "FilmSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"

#include <imgui.h>

#include "BlastFxSubsystem.h"
#include "BuildingSubsystem.h"
#include "ColonyHudSubsystem.h"
#include "FlyModeSubsystem.h"
#include "FreeHandSubsystem.h"
#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "OrdersSubsystem.h"
#include "OverseerSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogFilm, Log, All);

namespace
{
	constexpr float FilmDipSeconds = 0.35f;     // to black before the first shot
	constexpr float FilmBackSeconds = 0.8f;     // and out of black after the last
	constexpr float FilmHintSeconds = 5.0f;     // how long "Hold Space to skip" stays at the start
	constexpr float FilmPlaceSpeed = 7.0f;      // how fast the shots follow the player's head (breathing is smoothed away)
	constexpr float FilmReachSeconds = 0.7f;
	constexpr float FilmMachineCandela = 26.0f; // the light of a machine at 1 on its track
	constexpr float FilmFillShare = 0.22f;      // what the room gives back of it, from the camera's side
	const FLinearColor FilmBlue(0.45f, 0.72f, 1.0f);
	const FLinearColor FilmWhite(1.0f, 0.93f, 0.82f);

	FAutoConsoleCommandWithWorldAndArgs GFilmPlay(
		TEXT("Scene.Play"), TEXT("Plays a scene (data/defs/Scenes) at the thing on this map it belongs to; without a name, the first there is."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UFilmSubsystem* Films = World ? World->GetSubsystem<UFilmSubsystem>() : nullptr)
			{
				Films->PlayNamed(Args.IsEmpty() ? FString() : Args[0]);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GFilmSeek(
		TEXT("Scene.Seek"), TEXT("Jumps to this second of the scene that plays."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UFilmSubsystem* Films = World ? World->GetSubsystem<UFilmSubsystem>() : nullptr; Films && !Args.IsEmpty())
			{
				Films->Seek(FCString::Atof(*Args[0]));
			}
		}));

	/** The way a thing's front points on the map: the sim's facings are +y, +x, -y, -x. */
	FVector FilmFront(colony::Rot4 Rot)
	{
		switch (Rot)
		{
			case colony::Rot4::East: return FVector(1.0, 0.0, 0.0);
			case colony::Rot4::South: return FVector(0.0, -1.0, 0.0);
			case colony::Rot4::West: return FVector(-1.0, 0.0, 0.0);
			default: return FVector(0.0, 1.0, 0.0);
		}
	}

	/** A model's own space (cm): its front is +y, its left +x. Stage metres are x to the front, y to the left. */
	FVector FilmToModel(const colony::FilmVec& At)
	{
		return FVector(At.y, At.x, At.z) * 100.0;
	}

	/** Whether the line from A to B (stage metres, on the floor) comes within `Gap` of a box. */
	bool FilmCrosses(const FVector2D& A, const FVector2D& B, const FBox2D& Box, double Gap)
	{
		const FBox2D Wide = Box.ExpandBy(Gap);
		double In = 0.0;
		double Out = 1.0;
		const FVector2D Way = B - A;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const double From = Axis == 0 ? A.X : A.Y;
			const double Going = Axis == 0 ? Way.X : Way.Y;
			const double Low = Axis == 0 ? Wide.Min.X : Wide.Min.Y;
			const double High = Axis == 0 ? Wide.Max.X : Wide.Max.Y;
			if (FMath::Abs(Going) < 1.0e-6)
			{
				if (From < Low || From > High)
				{
					return false;
				}
				continue;
			}
			const double T0 = (Low - From) / Going;
			const double T1 = (High - From) / Going;
			In = FMath::Max(In, FMath::Min(T0, T1));
			Out = FMath::Min(Out, FMath::Max(T0, T1));
		}
		return In <= Out;
	}

	/** Text broken into lines no wider than `Width`. */
	TArray<FString> FilmWrap(ImFont* Font, float Size, const FString& Text, float Width)
	{
		TArray<FString> Words;
		Text.ParseIntoArray(Words, TEXT(" "));
		TArray<FString> Out;
		FString Row;
		for (const FString& Word : Words)
		{
			const FString Longer = Row.IsEmpty() ? Word : Row + TEXT(" ") + Word;
			if (!Row.IsEmpty() && Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, TCHAR_TO_UTF8(*Longer)).x > Width)
			{
				Out.Add(Row);
				Row = Word;
			}
			else
			{
				Row = Longer;
			}
		}
		if (!Row.IsEmpty())
		{
			Out.Add(Row);
		}
		return Out;
	}

	/** One line of text with its middle at X, over a soft shadow; returns its height. */
	float FilmText(ImDrawList* List, ImFont* Font, float Size, float X, float Y, const FString& Text, const FLinearColor& Color, float Alpha)
	{
		const FTCHARToUTF8 Utf8(*Text);
		const ImVec2 Wide = Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get());
		const float Left = X - Wide.x * 0.5f;
		const float Drop = FMath::Max(1.0f, Size * 0.06f);
		List->AddText(Font, Size, ImVec2(Left + Drop, Y + Drop), IM_COL32(0, 0, 0, static_cast<int32>(220 * Alpha)), Utf8.Get());
		List->AddText(Font, Size, ImVec2(Left, Y), IM_COL32(static_cast<int32>(255 * Color.R), static_cast<int32>(255 * Color.G), static_cast<int32>(255 * Color.B), static_cast<int32>(255 * Alpha)), Utf8.Get());
		return Wide.y;
	}
}

bool UFilmSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UFilmSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFilmSubsystem, STATGROUP_Tickables);
}

void UFilmSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Bridge;
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UFilmSubsystem::OnSimEvent);
	}
}

void UFilmSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = BridgeSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	bPlaying = false;
	Parts.Reset();
	Super::Deinitialize();
}

bool UFilmSubsystem::IsFilming(const UWorld* World)
{
	const UFilmSubsystem* Films = World ? World->GetSubsystem<UFilmSubsystem>() : nullptr;
	return Films && Films->bPlaying;
}

bool UFilmSubsystem::HandsFull(const UWorld* World, colony::Entity Pawn)
{
	const UFilmSubsystem* Films = World ? World->GetSubsystem<UFilmSubsystem>() : nullptr;
	return Films && Films->bPlaying && Films->Film.loose && Films->Watcher == Pawn;
}

void UFilmSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim() || bPlaying)
	{
		return;
	}
	if (Event.type == colony::EventType::StoryScene)
	{
		NextScene = UTF8_TO_TCHAR(Event.message.c_str());
		NextThing = colony::kNoEntity;
		NextWatcher = Event.thing;
	}
	else if (Event.type == colony::EventType::SiteThingUsed)
	{
		const colony::ThingView* Used = Bridge->GetCurrentSnapshot().find(Event.thing);
		const std::string Scene = Used && Used->def.valid() ? Bridge->GetSim()->defs().get(Used->def).text("use.scene") : std::string();
		if (Scene.empty())
		{
			return;
		}
		NextScene = UTF8_TO_TCHAR(Scene.c_str());
		NextThing = Event.thing;
		NextWatcher = Event.target;
	}
	else
	{
		return;
	}
	NextIn = FilmDipSeconds;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->PlayerCameraManager)
	{
		PC->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, FilmDipSeconds, FLinearColor::Black, false, true);
	}
}

bool UFilmSubsystem::PlayNamed(const FString& Scene)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Protagonist)
	{
		return false;
	}
	const colony::Entity Body = Protagonist->HasBodyInHand() ? Protagonist->GetControlled() : Protagonist->FindProtagonist();
	const colony::Def* Asked = Scene.IsEmpty() ? nullptr : Bridge->GetSim()->defs().find("Scenes", TCHAR_TO_UTF8(*Scene));
	if (Asked && Asked->flag("loose"))
	{
		return Play(Scene, colony::kNoEntity, Body);
	}
	for (const colony::ThingView& One : Bridge->GetCurrentSnapshot().things)
	{
		if (!One.def.valid() || One.category != colony::ThingCategory::Building)
		{
			continue;
		}
		const std::string Named = Bridge->GetSim()->defs().get(One.def).text("use.scene");
		const FString Its = UTF8_TO_TCHAR(Named.c_str());
		if (!Its.IsEmpty() && (Scene.IsEmpty() || Its.Equals(Scene, ESearchCase::IgnoreCase)))
		{
			return Play(Its, One.id, Body);
		}
	}
	UE_LOG(LogFilm, Warning, TEXT("No thing on this map has the scene '%s'"), *Scene);
	return false;
}

bool UFilmSubsystem::Play(const FString& Scene, colony::Entity InThing, colony::Entity InWatcher)
{
	UWorld* World = GetWorld();
	USimSubsystem* Bridge = BridgeSource.Get();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (bPlaying)
	{
		Finish(true, true);
	}
	if (!Bridge || !Bridge->GetSim() || !PC)
	{
		return false;
	}
	const colony::Def* Def = Bridge->GetSim()->defs().find("Scenes", TCHAR_TO_UTF8(*Scene));
	if (!Def)
	{
		UE_LOG(LogFilm, Warning, TEXT("There is no scene '%s'"), *Scene);
		return false;
	}
	Film = colony::readFilm(*Def);
	if (Film.shots.empty() || Film.seconds <= 0.0f || !Bridge->GetCurrentSnapshot().find(Film.loose ? InWatcher : InThing))
	{
		return false;
	}
	for (const std::string& Problem : colony::filmProblems(Film))
	{
		UE_LOG(LogFilm, Warning, TEXT("%s: %s"), *Scene, UTF8_TO_TCHAR(Problem.c_str()));
	}
	Thing = Film.loose ? colony::kNoEntity : InThing;
	Watcher = InWatcher;
	// Tools, windows and the other cameras go first: they belong to the view that is left.
	if (UFlyModeSubsystem* Fly = World->GetSubsystem<UFlyModeSubsystem>(); Fly && Fly->IsOn())
	{
		Fly->SetOn(false);
	}
	if (UFreeHandSubsystem* FreeHand = World->GetSubsystem<UFreeHandSubsystem>(); FreeHand && FreeHand->IsOn())
	{
		FreeHand->SetOn(false);
	}
	if (UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>(); Protagonist && Protagonist->IsBuildUiOpen())
	{
		Protagonist->CloseBuildUi();
	}
	if (UOrdersSubsystem* Orders = World->GetSubsystem<UOrdersSubsystem>())
	{
		Orders->CancelTool();
	}
	if (UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>())
	{
		Hud->CloseTabs();
	}
	bPlacesRead = false;
	Places = colony::FilmPlaces{};
	if (Film.loose)
	{
		ReadGround();
	}
	else
	{
		ReadRoom();
	}
	MakeStage();
	if (!Camera)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);
	}
	if (!Camera)
	{
		Finish(true, false);
		return false;
	}
	Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	if (ASimPawnActor* Actor = FindWatcher())
	{
		Actor->SetBodyHidden(false);  // seen from outside, also if the view was through its eyes
		Actor->SetPreviewLive(true);
	}
	SpeedBefore = FMath::Max(1, Bridge->GetSpeed());
	Generation = Bridge->GetSimGeneration();
	bPlaying = true;
	Seconds = 0.0f;
	CuesTo = -1.0f;
	HintLeft = FilmHintSeconds;
	SkipHeld = 0.0f;
	bReaching = false;
	Reach = 0.0f;
	bGrip = false;
	FistMiss = FVector::ZeroVector;
	LineNow = nullptr;
	LinesShown = 0;
	Bridge->SetSpeed(0);
	MovePlayer(0.0f);
	MoveCamera();
	PC->SetViewTarget(Camera);
	if (PC->PlayerCameraManager)
	{
		PC->PlayerCameraManager->StopCameraFade();  // from here the scene's own `fade` is what is black
	}
	UE_LOG(LogFilm, Log, TEXT("Scene '%s': %.0f s, %d shots, %d parts, %d things put out of the way, %s"), *Scene, Film.seconds, static_cast<int32>(Film.shots.size()),
		Parts.Num(), FMath::Max(0, Hidden.Num() - 1), bMirrored ? TEXT("mirrored") : TEXT("as written"));
	return true;
}

FVector UFilmSubsystem::StageToWorld(const colony::FilmVec& At) const
{
	return Origin + Ahead * (At.x * 100.0) + Side * (At.y * 100.0) + FVector(0.0, 0.0, At.z * 100.0);
}

colony::FilmVec UFilmSubsystem::WorldToStage(const FVector& World) const
{
	const FVector Off = (World - Origin) / 100.0;
	return colony::FilmVec{static_cast<float>(FVector::DotProduct(Off, Ahead)), static_cast<float>(FVector::DotProduct(Off, Side)), static_cast<float>(Off.Z)};
}

void UFilmSubsystem::ReadRoom()
{
	const USimSubsystem& Bridge = *BridgeSource;
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::ThingView& Seen = *Bridge.GetCurrentSnapshot().find(Thing);
	const entt::registry& Reg = Sim.things().registry();
	Ahead = FilmFront(Seen.rotation);
	Side = FVector(Ahead.Y, -Ahead.X, 0.0);  // to its left
	bMirrored = false;
	Origin = Bridge.SimToWorld(Seen.x, Seen.y, Seen.level);
	const colony::Footprint* Foot = Reg.try_get<colony::Footprint>(Thing);
	if (const UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>(); Buildings && Foot)
	{
		// As high as the model it stands in for.
		FTransform Placed;
		if (Buildings->GetPlacedTransform(Seen.def, Foot->origin, Seen.rotation, Placed))
		{
			Origin.Z = Placed.GetLocation().Z;
		}
	}
	// The room: of a place to explore the plan says it; elsewhere, as far as nothing blocks the way.
	colony::CellRect Room{0, 0, 0, 0, Seen.level};
	const int32 AtX = FMath::FloorToInt32(Seen.x + 0.01f);
	const int32 AtY = FMath::FloorToInt32(Seen.y + 0.01f);
	for (const colony::Site& Known : Sim.sites().sites())
	{
		for (const colony::SiteRoomInfo& One : Known.rooms)
		{
			if (AtX >= One.rect.minX && AtY >= One.rect.minY && AtX < One.rect.minX + One.rect.sizeX && AtY < One.rect.minY + One.rect.sizeY && Seen.level == One.rect.level)
			{
				Room = One.rect;
			}
		}
	}
	const auto Open = [&](const FVector& Way) -> float
	{
		if (Room.sizeX > 0)
		{
			const double Edge = Way.X > 0.5 ? Room.minX + Room.sizeX - Seen.x : Way.X < -0.5 ? Seen.x - Room.minX : Way.Y > 0.5 ? Room.minY + Room.sizeY - Seen.y : Seen.y - Room.minY;
			return static_cast<float>(FMath::Max(Edge, 0.5));
		}
		float Free = Foot ? static_cast<float>(FMath::Max(Foot->sizeX, Foot->sizeY)) * 0.5f : 0.5f;
		const colony::Map& Map = Sim.map();
		while (Free < 6.0f && Map.walkable(colony::CellPos{FMath::FloorToInt32(Seen.x + Way.X * (Free + 0.5f)), FMath::FloorToInt32(Seen.y + Way.Y * (Free + 0.5f)), Seen.level}))
		{
			Free += 1.0f;
		}
		return Free;
	};
	const float Left = Open(Side);
	const float Right = Open(-Side);
	if (Left < 1.8f && Right > Left + 0.5f)
	{
		bMirrored = true;  // no room on the side it was written for: the whole scene in a mirror
		Side = -Side;
	}
	Stage = colony::FilmStage{};
	Stage.frontX = Open(Ahead);
	Stage.backX = -Open(-Ahead);
	Stage.openY = bMirrored ? Right : Left;
	Stage.nearY = -(bMirrored ? Left : Right);

	// What stands where the camera goes, or between it and what it looks at, isn't there for as long as it plays: a film
	// crew moves the furniture too. Walls stay, and so does whatever is lower than the knee.
	Hidden.Reset();
	Hidden.Add(Thing);
	TArray<TPair<FVector2D, FVector2D>> Sights;
	for (float At = 0.0f; At < Film.seconds; At += 0.5f)
	{
		const colony::FilmView One = colony::filmView(Film, At, Stage, Places);
		Sights.Emplace(FVector2D(One.camera.x, One.camera.y), FVector2D(One.look.x, One.look.y));
	}
	for (const auto [Entity, Print] : Reg.view<const colony::Footprint>().each())
	{
		const colony::CellRect Rect = Print.rect();
		const bool bIndoors = Room.sizeX > 0 ? Rect.minX >= Room.minX && Rect.minY >= Room.minY && Rect.minX + Rect.sizeX <= Room.minX + Room.sizeX && Rect.minY + Rect.sizeY <= Room.minY + Room.sizeY
											  : false;
		if (!bIndoors || Entity == Thing || Rect.level != Seen.level || Print.isDoor || Print.obstacleDm < 5)
		{
			continue;
		}
		const colony::FilmVec A = WorldToStage(Bridge.SimToWorld(static_cast<float>(Rect.minX), static_cast<float>(Rect.minY), Rect.level));
		const colony::FilmVec B = WorldToStage(Bridge.SimToWorld(static_cast<float>(Rect.minX + Rect.sizeX), static_cast<float>(Rect.minY + Rect.sizeY), Rect.level));
		const FBox2D Box(FVector2D(FMath::Min(A.x, B.x), FMath::Min(A.y, B.y)), FVector2D(FMath::Max(A.x, B.x), FMath::Max(A.y, B.y)));
		if (Sights.ContainsByPredicate([&](const TPair<FVector2D, FVector2D>& Sight) { return FilmCrosses(Sight.Key, Sight.Value, Box, 0.15); }))
		{
			Hidden.Add(Entity);
		}
	}
}

void UFilmSubsystem::ReadGround()
{
	const USimSubsystem& Bridge = *BridgeSource;
	const colony::Map& Map = Bridge.GetSim()->map();
	const colony::ThingView& Her = *Bridge.GetCurrentSnapshot().find(Watcher);
	Hidden.Reset();
	bMirrored = false;
	constexpr float FilmHerX = 1.5f;  // where she stands on every stage
	const auto Free = [&](float X, float Y, const FVector& Way, float Far) -> float
	{
		float Out = 0.0f;
		while (Out < Far && Map.walkable(colony::CellPos{FMath::FloorToInt32(X + Way.X * (Out + 0.4f)), FMath::FloorToInt32(Y + Way.Y * (Out + 0.4f)), Her.level}))
		{
			Out += 0.4f;
		}
		return Out;
	};
	const ASimPawnActor* Actor = FindWatcher();
	const float Facing = Actor ? Actor->GetDrawnYaw() : 0.0f;
	float Best = -1.0f;
	FVector Turned = FVector::ForwardVector;
	// The way she looks already if there is room for the camera there; else the way with the most.
	for (int32 Turn = 0; Turn < 8 && Best < 3.6f; ++Turn)
	{
		const FVector Way = FRotator(0.0, Facing + 45.0f * Turn, 0.0).Vector();
		const FVector Across(-Way.Y, Way.X, 0.0);
		const float Before = Free(Her.x, Her.y, Way, 3.0f);
		const float AtX = Her.x + static_cast<float>(Way.X) * FMath::Min(Before, 1.0f);
		const float AtY = Her.y + static_cast<float>(Way.Y) * FMath::Min(Before, 1.0f);
		const float Room = Before + 0.5f * (Free(AtX, AtY, Across, 1.4f) + Free(AtX, AtY, -Across, 1.4f));
		if (Room > Best)
		{
			Best = Room;
			Turned = Way;
		}
	}
	Ahead = -Turned;
	Side = FVector(Ahead.Y, -Ahead.X, 0.0);
	Origin = Bridge.SimToWorld(Her.x, Her.y, Her.level) + Turned * (FilmHerX * 100.0);
	FVector Stands;
	if (Bridge.GetBlendedLocation(Watcher, Stands))
	{
		Origin.Z = Stands.Z;
	}
	const float Before = Free(Her.x, Her.y, Turned, 4.0f);
	const float CentreX = Her.x + static_cast<float>(Turned.X) * FMath::Min(Before, 1.0f);
	const float CentreY = Her.y + static_cast<float>(Turned.Y) * FMath::Min(Before, 1.0f);
	Stage = colony::FilmStage{};
	Stage.backX = FilmHerX - FMath::Max(Before, 1.2f);
	Stage.frontX = FilmHerX + FMath::Max(Free(Her.x, Her.y, Ahead, 3.0f), 0.6f);
	Stage.openY = FMath::Max(Free(CentreX, CentreY, Side, 4.0f), 0.9f);
	Stage.nearY = -FMath::Max(Free(CentreX, CentreY, -Side, 4.0f), 0.9f);
}

void UFilmSubsystem::MakeStage()
{
	UWorld* World = GetWorld();
	Parts.Reset();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder);
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	// The model's front (+y) to the front of the thing; in a mirror its left is on the other side.
	Root->SetWorldTransform(FTransform(FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(Ahead.Y, Ahead.X)) - 90.0, 0.0), Origin, FVector(bMirrored ? -1.0 : 1.0, 1.0, 1.0)));
	bool bAllThere = !Film.parts.empty();
	TArray<UStaticMesh*> Meshes;
	for (const colony::FilmPart& Part : Film.parts)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Part.mesh.c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet);
		bAllThere = bAllThere && Mesh;
		Meshes.Add(Mesh);
	}
	for (int32 I = 0; bAllThere && I < Meshes.Num(); ++I)
	{
		const colony::FilmPart& Part = Film.parts[static_cast<size_t>(I)];
		const auto Of = [&](const std::string& Name) { return std::find_if(Film.parts.begin(), Film.parts.end(), [&](const colony::FilmPart& P) { return P.name == Name; }); };
		const auto Parent = Of(Part.parent);
		const int32 ParentAt = Parent != Film.parts.end() ? static_cast<int32>(Parent - Film.parts.begin()) : INDEX_NONE;
		const bool bHangs = Parts.IsValidIndex(ParentAt);
		const FVector Pivot = FilmToModel(Part.pivot);
		FPart Made;
		Made.Name = UTF8_TO_TCHAR(Part.name.c_str());
		Made.bJaw = Part.name == "Jaw";
		Made.bHeld = Part.held;
		Made.Pitch = "pose:" + Part.name + ":pitch";
		Made.Yaw = "pose:" + Part.name + ":yaw";
		Made.Roll = "pose:" + Part.name + ":roll";
		Made.Rise = "pose:" + Part.name + ":rise";
		Made.Out = "pose:" + Part.name + ":out";
		Made.Rest = Pivot - (bHangs ? FilmToModel(Film.parts[static_cast<size_t>(ParentAt)].pivot) : FVector::ZeroVector);
		Made.Joint = NewObject<USceneComponent>(Holder);
		Made.Joint->SetupAttachment(bHangs ? Parts[ParentAt].Joint.Get() : Root);
		Made.Joint->SetRelativeLocation(Made.Rest);
		Made.Joint->RegisterComponent();
		UStaticMeshComponent* Drawn = NewObject<UStaticMeshComponent>(Holder);
		Drawn->SetStaticMesh(Meshes[I]);
		Drawn->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Drawn->SetMobility(EComponentMobility::Movable);
		Drawn->SetupAttachment(Made.Joint);
		Drawn->SetRelativeLocation(Part.own ? FVector::ZeroVector : -Pivot);
		Drawn->RegisterComponent();
		Parts.Add(MoveTemp(Made));
	}
	const auto MakeLight = [&](float RadiusCm, float SourceCm, bool bShadows) -> UPointLightComponent*
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetupAttachment(Root);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.0f);
		Light->SetAttenuationRadius(RadiusCm);
		Light->SetSourceRadius(SourceCm);
		Light->SetCastShadows(bShadows);
		Light->RegisterComponent();
		return Light;
	};
	MachineLight = MakeLight(900.0f, 14.0f, true);
	FillLight = MakeLight(500.0f, 40.0f, false);
	if (!bAllThere && !Film.loose)
	{
		Hidden.Remove(Thing);  // no moving copy: the thing itself plays the part, still
		if (!Film.parts.empty())
		{
			UE_LOG(LogFilm, Warning, TEXT("%s: the models of its parts aren't there, the thing itself stands in"), UTF8_TO_TCHAR(Film.name.c_str()));
		}
	}
	if (UBuildingSubsystem* Buildings = World->GetSubsystem<UBuildingSubsystem>())
	{
		Buildings->SetHiddenThings(Hidden);
	}
}

ASimPawnActor* UFilmSubsystem::FindWatcher() const
{
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	return Pawns && Watcher != colony::kNoEntity ? Pawns->FindPawn(Watcher) : nullptr;
}

void UFilmSubsystem::MovePlayer(float DeltaTime)
{
	ASimPawnActor* Actor = FindWatcher();
	if (!Actor)
	{
		return;
	}
	// It faces the machine, whatever way it was last seen turning.
	const float Want = static_cast<float>((-Ahead).Rotation().Yaw);
	Actor->SetPreviewSpin(FMath::FindDeltaAngleDegrees(Actor->GetDrawnYaw(), Want));
	const USkeletalMeshComponent* Mesh = Actor->GetMakeHumanMesh() ? Actor->GetMakeHumanMesh() : Actor->GetBody();
	if (!Mesh || !Mesh->DoesSocketExist(TEXT("head")))
	{
		return;
	}
	const FVector Head = Mesh->GetSocketLocation(TEXT("head"));
	const FVector Chest = Mesh->DoesSocketExist(TEXT("spine_03")) ? Mesh->GetSocketLocation(TEXT("spine_03")) : Head - FVector(0.0, 0.0, 35.0);
	const colony::FilmVec Face = WorldToStage(Head - Ahead * 8.0 + FVector(0.0, 0.0, 7.0));  // the eyes, from the joint under the skull
	const colony::FilmVec You = WorldToStage(Chest);
	const auto Follow = [&](colony::FilmVec& Now, const colony::FilmVec& To)
	{
		const float Speed = bPlacesRead ? FilmPlaceSpeed : 0.0f;  // 0: at once
		Now.x = FMath::FInterpTo(Now.x, To.x, DeltaTime, Speed);
		Now.y = FMath::FInterpTo(Now.y, To.y, DeltaTime, Speed);
		Now.z = FMath::FInterpTo(Now.z, To.z, DeltaTime, Speed);
	};
	Follow(Places.face, Face);
	Follow(Places.you, You);
	bPlacesRead = true;
}

void UFilmSubsystem::DoCue(const colony::FilmCue& Cue)
{
	UWorld* World = GetWorld();
	ASimPawnActor* Actor = FindWatcher();
	if (Cue.what == "sound")
	{
		if (USoundSubsystem* Sound = World->GetSubsystem<USoundSubsystem>())
		{
			Sound->PlayCue(UTF8_TO_TCHAR(Cue.value.c_str()), Origin, true);
		}
	}
	else if (Cue.what == "dust")
	{
		// Shaken off the ceiling, all over the room.
		UBlastFxSubsystem* Fx = World->GetSubsystem<UBlastFxSubsystem>();
		for (int32 I = 0; Fx && Fx->IsReady() && I < 14; ++I)
		{
			const colony::FilmVec At{FMath::FRandRange(Stage.backX + 0.8f, FMath::Min(Stage.frontX, 5.0f)), FMath::FRandRange(Stage.nearY + 0.2f, Stage.openY - 0.2f), FMath::FRandRange(2.2f, 2.65f)};
			Fx->AddEntrySmoke(StageToWorld(At), FVector(FMath::FRandRange(-6.0f, 6.0f), FMath::FRandRange(-6.0f, 6.0f), FMath::FRandRange(-38.0f, -18.0f)), 18.0f,
				FMath::FRandRange(90.0f, 170.0f), FMath::FRandRange(4.0f, 7.0f), 0.16f, FLinearColor(0.46f, 0.42f, 0.36f), 0.0f);
		}
	}
	else if (Actor && (Cue.what == "kneel" || Cue.what == "stand"))
	{
		Actor->SetFreeHandKneel(Cue.what == "kneel");
	}
	else if (Actor && Cue.what == "feel")
	{
		Actor->SetLiveFace(true, Cue.value.empty() ? NAME_None : FName(UTF8_TO_TCHAR(Cue.value.c_str())), false);
	}
	else if (Cue.what == "hand" || Cue.what == "grip" || Cue.what == "handDown")
	{
		bReaching = Cue.what != "handDown";
		bGrip = Cue.what == "grip" || (bGrip && Cue.what == "handDown");
		Reach = Cue.what == "grip" ? 1.0f : Reach;  // it had it before the picture came up
	}
}

bool UFilmSubsystem::FindFist(FTransform& Out) const
{
	const ASimPawnActor* Actor = FindWatcher();
	return Actor && HoldDraw::BladeFrame(HoldDraw::VisibleMesh(*Actor), true, Out);
}

void UFilmSubsystem::ReachOut(float DeltaTime)
{
	Reach = FMath::FInterpConstantTo(Reach, bReaching ? 1.0f : 0.0f, DeltaTime, 1.0f / FilmReachSeconds);
	const ASimPawnActor* Actor = FindWatcher();
	const USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
	UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		return;
	}
	const auto Place = std::find_if(Film.places.begin(), Film.places.end(), [](const colony::FilmPlace& P) { return P.name == "hand"; });
	FMakeHumanHandGoal Goal;
	if (Reach > 0.0f && Place != Film.places.end())
	{
		Goal.Alpha = FMath::SmoothStep(0.0f, 1.0f, Reach);
		const FVector Want = StageToWorld(Place->at);
		FTransform Fist;
		FQuat Wrist = FQuat::Identity;
		if (bGrip && FindFist(Fist))
		{
			// The goal is the wrist's; what hangs there hangs from the fist. The back of the hand up, knuckles away from her.
			const FTransform Hand = Mesh->GetSocketTransform(TEXT("hand_r"));
			const FQuat Shut = FRotationMatrix::MakeFromXZ(-Side, (-Ahead + FVector(0.0, 0.0, -0.35)).GetSafeNormal()).ToQuat();
			Wrist = Shut * (Hand.GetRotation().Inverse() * Fist.GetRotation()).Inverse();
			if (bReaching && Reach >= 1.0f)
			{
				FistMiss = (FistMiss + (Want - Fist.GetLocation()) * FMath::Min(1.0f, DeltaTime * 8.0f)).GetClampedToMaxSize(18.0);
			}
		}
		const FTransform& Body = Mesh->GetComponentTransform();
		Goal.Target = FTransform(Body.InverseTransformRotation(Wrist), Body.InverseTransformPosition(Want + FistMiss));
		Goal.bRotation = bGrip;
		Goal.bBow = !bGrip;
		Goal.bCurl = bGrip;
		Goal.bClearTorso = bGrip;
	}
	Anim->SetFreeHandGoal(true, Goal);
}

void UFilmSubsystem::PlaySounds()
{
	USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (!Sound)
	{
		return;
	}
	uint64 Key = 0xF11A000000000000ULL;
	for (const colony::FilmLoop& Loop : Film.loops)
	{
		++Key;
		const float Gain = colony::filmTrack(Film, ("sound:" + Loop.name).c_str(), Seconds, 1.0f);
		if (Gain > 0.005f)
		{
			Sound->HoldLoop(UTF8_TO_TCHAR(Loop.cue.c_str()), Key, StageToWorld(Loop.at), Gain);
		}
	}
}

void UFilmSubsystem::MoveParts()
{
	const float Words = colony::filmWords(Film, Seconds);
	for (FPart& Part : Parts)
	{
		const float Pitch = colony::filmTrack(Film, Part.Pitch.c_str(), Seconds) + (Part.bJaw ? Words * 7.0f : 0.0f);
		const float Yaw = colony::filmTrack(Film, Part.Yaw.c_str(), Seconds);
		const float Roll = colony::filmTrack(Film, Part.Roll.c_str(), Seconds);
		// In the model's space, front +y and left +x: a nod is down and forwards, a turn to its left, a tilt to its left.
		const FQuat Nod(FVector(-1.0, 0.0, 0.0), FMath::DegreesToRadians(Pitch));
		const FQuat Turn(FVector(0.0, 0.0, -1.0), FMath::DegreesToRadians(Yaw));
		const FQuat Tilt(FVector(0.0, 1.0, 0.0), FMath::DegreesToRadians(Roll));
		Part.Joint->SetRelativeRotation(Turn * Nod * Tilt);
		// Lifted, or taken away: towards the player, and off the picture altogether from 50 m on.
		const float Rise = colony::filmTrack(Film, Part.Rise.c_str(), Seconds);
		const float Out = colony::filmTrack(Film, Part.Out.c_str(), Seconds);
		Part.Joint->SetRelativeLocation(Part.Rest + FilmToModel(colony::FilmVec{Out < 50.0f ? Out : 0.0f, 0.0f, Rise}));
		Part.Joint->SetVisibility(Out < 50.0f, true);
		FTransform Fist;
		if (Part.bHeld && Reach > 0.0f && FindFist(Fist))
		{
			Part.Joint->SetWorldLocation(Fist.GetLocation());  // it hangs there, whatever the hand does
		}
	}
	// The machine's light: a beat with every word it says, blue while it is ill, white when it is let be.
	const float Light = colony::filmTrack(Film, "light", Seconds, 0.0f);
	const float White = FMath::Clamp(colony::filmTrack(Film, "white", Seconds, 1.0f), 0.0f, 1.0f);
	const float Candela = Light * FilmMachineCandela * (0.86f + 0.3f * Words);
	const FLinearColor Color = FMath::Lerp(FilmBlue, FilmWhite, White);
	const auto Crystal = std::find_if(Film.places.begin(), Film.places.end(), [](const colony::FilmPlace& P) { return P.name == "crystal"; });
	if (MachineLight)
	{
		MachineLight->SetWorldLocation(StageToWorld(Crystal != Film.places.end() ? Crystal->at : colony::FilmVec{0.0f, 0.0f, 1.6f}));
		MachineLight->SetLightColor(Color);
		MachineLight->SetIntensity(Candela);
	}
	if (FillLight)
	{
		FillLight->SetWorldLocation(StageToWorld(colony::FilmVec{1.15f, FMath::Min(0.8f, Stage.openY - 0.3f), 1.75f}));
		FillLight->SetLightColor(Color);
		FillLight->SetIntensity(Candela * FilmFillShare);
	}
}

void UFilmSubsystem::MoveCamera()
{
	View = colony::filmView(Film, Seconds, Stage, Places);
	if (!Camera || View.shot < 0)
	{
		return;
	}
	FVector At = StageToWorld(View.camera);
	FRotator Look = (StageToWorld(View.look) - At).Rotation();
	// Held in a hand: slow, small and never the same twice.
	const auto Wander = [&](float Rate, float Lane) { return FMath::PerlinNoise1D(Seconds * Rate + Lane * 37.7f); };
	At += (Side * Wander(0.45f, 1.0f) + FVector(0.0, 0.0, 1.0) * Wander(0.6f, 2.0f)) * (1.6f * View.shake);
	Look.Yaw += Wander(0.55f, 3.0f) * 0.9f * View.shake;
	Look.Pitch += Wander(0.7f, 4.0f) * 0.7f * View.shake;
	Look.Roll = View.roll * (bMirrored ? -1.0f : 1.0f) + Wander(0.4f, 5.0f) * 0.5f * View.shake;
	Camera->SetActorLocationAndRotation(At, Look);
	UCameraComponent* Lens = Camera->GetCameraComponent();
	Lens->SetFieldOfView(View.fov);
	FPostProcessSettings& Post = Lens->PostProcessSettings;
	Post.bOverride_DepthOfFieldSensorWidth = true;
	Post.DepthOfFieldSensorWidth = 36.0f;
	Post.bOverride_DepthOfFieldFstop = true;
	Post.DepthOfFieldFstop = View.fstop;
	Post.bOverride_DepthOfFieldFocalDistance = true;
	Post.DepthOfFieldFocalDistance = View.focus * 100.0f;
}

void UFilmSubsystem::Seek(float ToSeconds)
{
	if (bPlaying)
	{
		Seconds = FMath::Clamp(ToSeconds, 0.0f, Film.seconds);
		CuesTo = Seconds;  // what it jumped over isn't done
	}
}

void UFilmSubsystem::Skip()
{
	if (bPlaying)
	{
		Finish(true, true);
	}
}

void UFilmSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = BridgeSource.Get();
	if (NextIn >= 0.0f)
	{
		NextIn -= DeltaTime;
		if (NextIn < 0.0f && !Play(NextScene, NextThing, NextWatcher))
		{
			// Nothing to play: out of the dark again.
			const APlayerController* PC = GetWorld()->GetFirstPlayerController();
			if (PC && PC->PlayerCameraManager)
			{
				PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, FilmBackSeconds, FLinearColor::Black, false, false);
			}
		}
	}
	if (!bPlaying)
	{
		return;
	}
	if (!Bridge || !Bridge->GetSim() || Bridge->GetSimGeneration() != Generation || Bridge->IsTitleBackdrop())
	{
		Finish(true, false);  // another game was loaded: it has its own view
		return;
	}
	Bridge->SetSpeed(0);  // nothing else starts it while the scene runs
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if (!PC || (Hud && (Hud->IsGameMenuOpen() || Hud->IsMainMenuOpen())))
	{
		return;  // the menu is up: the scene waits under it
	}
	if (PC->GetViewTarget() != Camera)
	{
		PC->SetViewTarget(Camera);
	}
	const float Step = FMath::Min(DeltaTime, 0.1f);  // a hitch must not swallow a line
	Seconds += Step;
	for (const colony::FilmCue* Cue : colony::filmCues(Film, CuesTo, Seconds))
	{
		DoCue(*Cue);
	}
	CuesTo = Seconds;
	MovePlayer(Step);
	ReachOut(Step);
	MoveParts();
	MoveCamera();
	PlaySounds();
	if (View.line != LineNow)
	{
		LineNow = View.line;
		LinesShown += LineNow ? 1 : 0;
		if (USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>(); LineNow && Sound && !LineNow->voice.empty())
		{
			Sound->PlayCue(UTF8_TO_TCHAR(LineNow->voice.c_str()), Origin, true);
		}
	}
	// Skipping: Space held. Any key brings the hint back.
	HintLeft = FMath::Max(0.0f, HintLeft - Step);
	if (PC->WasInputKeyJustPressed(EKeys::AnyKey))
	{
		HintLeft = FMath::Max(HintLeft, 2.5f);
	}
	SkipHeld = PC->IsInputKeyDown(EKeys::SpaceBar) ? SkipHeld + Step : 0.0f;
	Draw(Step);
	if (SkipHeld >= Film.skipHold)
	{
		Finish(true, true);
	}
	else if (Seconds >= Film.seconds)
	{
		Finish(false, true);
	}
}

void UFilmSubsystem::Draw(float DeltaTime)
{
	const ImGui::FScopedContext ScopedContext;
	const ImGuiViewport* Viewport = ScopedContext ? ImGui::GetMainViewport() : nullptr;
	if (!Viewport || Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const ImVec2 Low = Viewport->Pos;
	const ImVec2 High(Low.x + Viewport->Size.x, Low.y + Viewport->Size.y);
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 0.75f, 3.0f);
	const float Middle = (Low.x + High.x) * 0.5f;
	ImDrawList* List = ImGui::GetForegroundDrawList();
	ImFont* Font = ImGui::GetFont();
	const float Fade = FMath::Clamp(colony::filmTrack(Film, "fade", Seconds, 0.0f), 0.0f, 1.0f);
	if (Fade > 0.0f)
	{
		List->AddRectFilled(Low, High, IM_COL32(0, 0, 0, static_cast<int32>(255 * Fade)));
	}
	const float Bar = Film.aspect > 0.0f ? FMath::Max(0.0f, (Viewport->Size.y - Viewport->Size.x / Film.aspect) * 0.5f) : 0.0f;
	if (Bar > 0.0f)
	{
		List->AddRectFilled(Low, ImVec2(High.x, Low.y + Bar), IM_COL32(0, 0, 0, 255));
		List->AddRectFilled(ImVec2(Low.x, High.y - Bar), High, IM_COL32(0, 0, 0, 255));
	}
	if (LineNow)
	{
		const colony::FilmSpeaker* Speaker = Film.speaker(LineNow->who);
		const FLinearColor Color = Speaker ? FLinearColor(Speaker->color[0], Speaker->color[1], Speaker->color[2]) : FLinearColor::White;
		const float Into = View.into - LineNow->at;
		const float Alpha = FMath::Clamp(FMath::Min(Into, LineNow->seconds - Into) / 0.15f, 0.0f, 1.0f);
		const float Size = 30.0f * Scale;
		const TArray<FString> Rows = FilmWrap(Font, Size, UTF8_TO_TCHAR(LineNow->text.c_str()), FMath::Min(Viewport->Size.x * 0.72f, 1150.0f * Scale));
		const bool bNamed = Speaker && !Speaker->narrator && !Speaker->name.empty();
		const float Row = Size * 1.25f;
		const float Tall = Row * Rows.Num() + (bNamed ? Size * 0.95f : 0.0f);
		// In the lower bar if it fits there, else standing on its edge.
		float Y = Bar >= Tall + 12.0f * Scale ? High.y - Bar + (Bar - Tall) * 0.5f : High.y - FMath::Max(Bar, 40.0f * Scale) - Tall - 14.0f * Scale;
		if (bNamed)
		{
			FilmText(List, Font, Size * 0.7f, Middle, Y, UTF8_TO_TCHAR(Speaker->name.c_str()), Color * 0.8f, Alpha);
			Y += Size * 0.95f;
		}
		for (const FString& One : Rows)
		{
			FilmText(List, Font, Size, Middle, Y, One, Color, Alpha);
			Y += Row;
		}
	}
	if (HintLeft > 0.0f || SkipHeld > 0.0f)
	{
		const float Alpha = SkipHeld > 0.0f ? 1.0f : 0.75f * FMath::Clamp(HintLeft / 0.6f, 0.0f, 1.0f);
		const float Size = 19.0f * Scale;
		const FString Hint = TEXT("Hold Space to skip");
		const float Wide = Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, TCHAR_TO_UTF8(*Hint)).x;
		const float X = High.x - 40.0f * Scale - Wide * 0.5f;
		const float Y = Low.y + 26.0f * Scale;
		const float Tall = FilmText(List, Font, Size, X, Y, Hint, FLinearColor::White, Alpha);
		if (SkipHeld > 0.0f)
		{
			const float Done = FMath::Clamp(SkipHeld / FMath::Max(Film.skipHold, 0.05f), 0.0f, 1.0f);
			List->AddRectFilled(ImVec2(X - Wide * 0.5f, Y + Tall + 5.0f * Scale), ImVec2(X - Wide * 0.5f + Wide * Done, Y + Tall + 8.0f * Scale), IM_COL32(255, 255, 255, 230));
		}
	}
}

void UFilmSubsystem::Finish(bool bSkipped, bool bGiveBack)
{
	bPlaying = false;
	++Finished;
	LineNow = nullptr;
	UWorld* World = GetWorld();
	if (USoundSubsystem* Sound = World->GetSubsystem<USoundSubsystem>())
	{
		Sound->StopHeldLoops();
	}
	if (UBuildingSubsystem* Buildings = World->GetSubsystem<UBuildingSubsystem>())
	{
		Buildings->SetHiddenThings({});
	}
	Hidden.Reset();
	if (ASimPawnActor* Actor = FindWatcher())
	{
		Actor->SetPreviewLive(false);
		Actor->SetPreviewSpin(0.0f);
		Actor->SetFreeHandKneel(false);
		Actor->SetLiveFace(true);
		bReaching = false;
		bGrip = false;
		ReachOut(FilmReachSeconds);  // the hand back at its side
	}
	Parts.Reset();
	MachineLight = nullptr;
	FillLight = nullptr;
	if (IsValid(Holder.Get()))
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	APlayerController* PC = World->GetFirstPlayerController();
	if (bGiveBack && PC)
	{
		if (USimSubsystem* Bridge = BridgeSource.Get())
		{
			Bridge->SetSpeed(SpeedBefore);
		}
		const UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>();
		if (Protagonist && Protagonist->HasBodyInHand())
		{
			AProtagonistPawn* Body = Protagonist->GetBody();
			PC->SetViewTarget(Body);
			Body->SnapCamera();
		}
		else if (UOverseerSubsystem* Overseer = World->GetSubsystem<UOverseerSubsystem>())
		{
			Overseer->EnterOverseerMode();
		}
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, FilmBackSeconds, FLinearColor::Black, false, false);
		}
	}
	if (IsValid(Camera.Get()))
	{
		Camera->Destroy();
	}
	Camera = nullptr;
	UE_LOG(LogFilm, Log, TEXT("Scene over after %.1f s%s"), Seconds, bSkipped ? TEXT(", skipped") : TEXT(""));
}
