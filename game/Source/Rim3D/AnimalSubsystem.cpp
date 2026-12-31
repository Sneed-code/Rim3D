#include "AnimalSubsystem.h"

#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "AnimalActor.h"
#include "FrameCost.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Snapshot.h"

DEFINE_LOG_CATEGORY_STATIC(LogSimAnimals, Log, All);

namespace
{
	TAutoConsoleVariable<float> GAnimalsNearDistance(TEXT("Animals.NearDistance"), 40.0f,
		TEXT("Metres within which animals animate every frame."));
	TAutoConsoleVariable<float> GAnimalsMidDistance(TEXT("Animals.MidDistance"), 120.0f,
		TEXT("Metres within which animals animate 8 times a second; beyond it they hold a frozen pose."));
	TAutoConsoleVariable<float> GAnimalsHideDistance(TEXT("Animals.HideDistance"), 400.0f,
		TEXT("Metres beyond which animals are not drawn."));

	const TCHAR* const AnimalArtFolder = TEXT("/Game/Rim3D/Generated/Animals/");
	// The model used for a def that is not in the art table (no model yet, or a new def).
	const TCHAR* const AnimalFallbackModel = TEXT("Husky");

	uint32 AnimalKey(colony::Entity Thing)
	{
		return static_cast<uint32>(entt::to_integral(Thing));
	}

	/** Loads "/Game/Folder/Asset" (the asset named like its package) or a full "/Game/Folder/Asset.Asset" path. */
	template <typename T>
	T* AnimalLoadPath(const FString& Path)
	{
		const FString Package = FPackageName::ObjectPathToPackageName(Path);
		if (!FPackageName::DoesPackageExist(Package))
		{
			return nullptr;
		}
		return LoadObject<T>(nullptr, *(Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path)));
	}

	template <typename T>
	T* AnimalLoad(const FString& Model, const FString& Name)
	{
		const FString Package = FString(AnimalArtFolder) / Model / Name;
		return FPackageName::DoesPackageExist(Package) ? LoadObject<T>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
	}
}

bool USimAnimalSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId USimAnimalSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USimAnimalSubsystem, STATGROUP_Tickables);
}

void USimAnimalSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* const Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		CrossedHandle = Bridge->OnCrossed.AddUObject(this, &USimAnimalSubsystem::OnCrossed);
		PassedHandle = Bridge->OnPassed.AddUObject(this, &USimAnimalSubsystem::OnPassed);
		EventSource = Bridge;
	}
}

void USimAnimalSubsystem::LoadArtTable()
{
	bArtTried = true;
	// assets/ sits beside the sim's data folder, so a packaged game started with -SimData=<repo>\data finds it too.
	const USimSubsystem* Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	const FString Repo = Bridge && !Bridge->GetDataRoot().IsEmpty() ? Bridge->GetDataRoot() / TEXT("..") : FPaths::ProjectDir() / TEXT("..");
	FString File = FPaths::ConvertRelativePathToFull(Repo / TEXT("assets/animal_art.json"));
	FPaths::CollapseRelativeDirectories(File);
	if (!FPaths::FileExists(File))
	{
		File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/animal_art.json"));  // tests on fixture defs
	}
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogSimAnimals, Error, TEXT("Cannot read %s; animals are drawn as %s"), *File, AnimalFallbackModel);
		return;
	}
	// The Astra war machines' sounds (assets/mech_sounds.json beside it; tools/astra_mechs/wire_mechs.py).
	{
		FString SoundText;
		TSharedPtr<FJsonObject> SoundRoot;
		const TSharedPtr<FJsonObject>* ByModel = nullptr;
		if (FFileHelper::LoadFileToString(SoundText, *(FPaths::GetPath(File) / TEXT("mech_sounds.json"))) &&
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SoundText), SoundRoot) && SoundRoot.IsValid() &&
			SoundRoot->TryGetObjectField(TEXT("models"), ByModel))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*ByModel)->Values)
			{
				const TSharedPtr<FJsonObject> One = Pair.Value->AsObject();
				FSimMechSounds& Out = MechSounds.Add(FName(*Pair.Key));
				if (const TSharedPtr<FJsonObject>* States = nullptr; One->TryGetObjectField(TEXT("states"), States))
				{
					for (const TPair<FString, TSharedPtr<FJsonValue>>& State : (*States)->Values)
					{
						Out.States.Add(FName(*State.Key), State.Value->AsString());
					}
				}
				if (const TArray<TSharedPtr<FJsonValue>>* Events = nullptr; One->TryGetArrayField(TEXT("events"), Events))
				{
					for (const TSharedPtr<FJsonValue>& Value : *Events)
					{
						const TSharedPtr<FJsonObject> Ev = Value->AsObject();
						FSimMechClipSound Clip;
						Clip.Time = static_cast<float>(Ev->GetNumberField(TEXT("t")));
						Clip.Cue = Ev->GetStringField(TEXT("cue"));
						if (FString Bone; Ev->TryGetStringField(TEXT("bone"), Bone))
						{
							Clip.Bone = FName(*Bone);
						}
						Out.ByRole.FindOrAdd(FName(*Ev->GetStringField(TEXT("role")))).Add(Clip);
					}
				}
				if (const TArray<TSharedPtr<FJsonValue>>* Fx = nullptr; One->TryGetArrayField(TEXT("fx"), Fx))
				{
					for (const TSharedPtr<FJsonValue>& Bone : *Fx)
					{
						Out.FxBones.Add(FName(*Bone->AsString()));
					}
				}
			}
		}
	}
	if (const TSharedPtr<FJsonObject>* Lengths = nullptr; Root->TryGetObjectField(TEXT("lengthM"), Lengths))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Lengths)->Values)
		{
			LengthsCm.Add(FName(*Pair.Key), static_cast<float>(Pair.Value->AsNumber() * 100.0));
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Imports = nullptr;
	if (Root->TryGetArrayField(TEXT("imports"), Imports))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Imports)
		{
			const TSharedPtr<FJsonObject> Entry = Value->AsObject();
			if (!Entry.IsValid())
			{
				continue;
			}
			double YawValue = -90.0, Walk = 140.0, Gallop = 450.0;
			Entry->TryGetNumberField(TEXT("yaw"), YawValue);
			Entry->TryGetNumberField(TEXT("walkCm"), Walk);
			Entry->TryGetNumberField(TEXT("gallopCm"), Gallop);
			const FName ModelName(*Entry->GetStringField(TEXT("model")));
			ImportLooks.Add(ModelName, FVector3f(YawValue, Walk, Gallop));
			{
				FSimAnimalModel Ride;
				if (double Speed = 0.0; Entry->TryGetNumberField(TEXT("trotFrom"), Speed))
				{
					Ride.TrotFrom = static_cast<float>(Speed);
				}
				if (double Speed = 0.0; Entry->TryGetNumberField(TEXT("trotCm"), Speed))
				{
					Ride.TrotClipSpeed = FMath::Max(static_cast<float>(Speed), 10.0f);
				}
				if (double Speed = 0.0; Entry->TryGetNumberField(TEXT("gallopFrom"), Speed))
				{
					Ride.GallopFrom = static_cast<float>(Speed);
				}
				if (const TSharedPtr<FJsonObject>* Rider = nullptr; Entry->TryGetObjectField(TEXT("rider"), Rider))
				{
					const auto Point = [Rider](const TCHAR* Key, FVector& Into)
					{
						const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
						if (!(*Rider)->TryGetArrayField(Key, Values) || Values->Num() != 3)
						{
							return false;
						}
						Into = FVector((*Values)[0]->AsNumber(), (*Values)[1]->AsNumber(), (*Values)[2]->AsNumber());
						return true;
					};
					Ride.bRideSeat = Point(TEXT("seatM"), Ride.RideSeatM) && Point(TEXT("footM"), Ride.RideFootM) && Point(TEXT("handM"), Ride.RideHandM);
					if (FString Bone; (*Rider)->TryGetStringField(TEXT("bone"), Bone))
					{
						Ride.RideBone = FName(*Bone);
					}
				}
				if (const TSharedPtr<FJsonObject>* Mouth = nullptr; Entry->TryGetObjectField(TEXT("mouth"), Mouth))
				{
					FString HeadBone;
					FString JawBone;
					if ((*Mouth)->TryGetStringField(TEXT("head"), HeadBone) && (*Mouth)->TryGetStringField(TEXT("jaw"), JawBone))
					{
						Ride.MouthHead = FName(*HeadBone);
						Ride.MouthJaw = FName(*JawBone);
						(*Mouth)->TryGetNumberField(TEXT("turn"), Ride.MouthTurnDeg);
						(*Mouth)->TryGetNumberField(TEXT("tip"), Ride.MouthTipDeg);
						const TArray<TSharedPtr<FJsonValue>>* Lips = nullptr;
						if ((*Mouth)->TryGetArrayField(TEXT("lips"), Lips) && Lips->Num() == 2)
						{
							Ride.MouthLipsM = FVector2D((*Lips)[0]->AsNumber(), (*Lips)[1]->AsNumber());
						}
					}
				}
				if (const TSharedPtr<FJsonObject>* Lamp = nullptr; Entry->TryGetObjectField(TEXT("lamp"), Lamp))
				{
					FString LampBone;
					const TArray<TSharedPtr<FJsonValue>>* Colour = nullptr;
					if ((*Lamp)->TryGetStringField(TEXT("bone"), LampBone) && (*Lamp)->TryGetArrayField(TEXT("colour"), Colour) && Colour->Num() == 3)
					{
						Ride.LampBone = FName(*LampBone);
						Ride.LampColour = FLinearColor((*Colour)[0]->AsNumber(), (*Colour)[1]->AsNumber(), (*Colour)[2]->AsNumber());
						(*Lamp)->TryGetNumberField(TEXT("candela"), Ride.LampCandela);
						(*Lamp)->TryGetNumberField(TEXT("reachM"), Ride.LampReachM);
						(*Lamp)->TryGetBoolField(TEXT("steady"), Ride.bLampSteady);
					}
				}
				ImportRides.Add(ModelName, Ride);
			}
			if (Entry->HasField(TEXT("packs")))
			{
				ImportPacks.Add(ModelName);
			}
			if (const TSharedPtr<FJsonObject>* Heavy = nullptr; Entry->TryGetObjectField(TEXT("heavyWalk"), Heavy))
			{
				double MadeCm = 125.0;
				(*Heavy)->TryGetNumberField(TEXT("walkCm"), MadeCm);
				HeavyWalkCm.Add(ModelName, FMath::Max(static_cast<float>(MadeCm), 10.0f));
			}
			if (Entry->HasField(TEXT("tack")))
			{
				ImportTacks.Add(ModelName);
			}
			if (FString Fit; Entry->TryGetStringField(TEXT("fit"), Fit) && Fit == TEXT("pose"))
			{
				FitFromPose.Add(ModelName);
			}
			if (bool bRecentre = false; Entry->TryGetBoolField(TEXT("recentre"), bRecentre) && bRecentre)
			{
				Recentred.Add(ModelName);
			}
			if (double Fix = 1.0; Entry->TryGetNumberField(TEXT("sizeFix"), Fix) && Fix > 0.0)
			{
				SizeFixes.Add(ModelName, static_cast<float>(Fix));
			}
			if (const TSharedPtr<FJsonObject>* Paths = nullptr; Entry->TryGetObjectField(TEXT("assets"), Paths))
			{
				TMap<FString, FString>& Roles = ImportAssets.Add(ModelName);
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Paths)->Values)
				{
					Roles.Add(Pair.Key, Pair.Value->AsString());
				}
			}
			if (const TSharedPtr<FJsonObject>* RigJson = nullptr; Entry->TryGetObjectField(TEXT("rig"), RigJson))
			{
				FSimMachineRig Rig;
				if (Rig.Read(**RigJson))
				{
					Rigs.Add(ModelName, Rig);
				}
			}
			if (const TSharedPtr<FJsonObject>* Gaze = nullptr; Entry->TryGetObjectField(TEXT("gaze"), Gaze))
			{
				TArray<FName>& Eyes = ImportGazes.Add(ModelName);
				FString Great;
				(*Gaze)->TryGetStringField(TEXT("great"), Great);  // a lich has none: its rays come out of its hands
				Eyes.Add(FName(*Great));
				bool bHands = false;
				if ((*Gaze)->TryGetBoolField(TEXT("hands"), bHands) && bHands)
				{
					ImportGazeHands.Add(ModelName);
				}
				for (const TSharedPtr<FJsonValue>& One : (*Gaze)->GetArrayField(TEXT("eyes")))
				{
					Eyes.Add(FName(*One->AsString()));
				}
			}
			if (const TSharedPtr<FJsonObject>* DroolJson = nullptr; Entry->TryGetObjectField(TEXT("drool"), DroolJson))
			{
				const auto Way = [](const TSharedPtr<FJsonObject>& From, const TCHAR* Field)
				{
					const TArray<TSharedPtr<FJsonValue>>& Three = From->GetArrayField(Field);  // ahead, to its left, up
					return Three.Num() == 3 ? FVector(Three[0]->AsNumber(), -Three[1]->AsNumber(), Three[2]->AsNumber()) : FVector::ZeroVector;
				};
				FSimAnimalModel& Wet = ImportDrools.Add(ModelName);
				Wet.DroolRest = static_cast<float>((*DroolJson)->GetNumberField(TEXT("rest")));
				for (const TSharedPtr<FJsonValue>& PlaceValue : (*DroolJson)->GetArrayField(TEXT("places")))
				{
					const TSharedPtr<FJsonObject> PlaceJson = PlaceValue->AsObject();
					FSimDroolPlace& Place = Wet.Drool.AddDefaulted_GetRef();
					Place.Bone = FName(*PlaceJson->GetStringField(TEXT("bone")));
					Place.FromBoneM = Way(PlaceJson, TEXT("at"));
					Place.Out = Way(PlaceJson, TEXT("out"));
					Place.Wet = static_cast<float>(PlaceJson->GetNumberField(TEXT("wet")));
					Place.FreeM = static_cast<float>(PlaceJson->GetNumberField(TEXT("free")));
					PlaceJson->TryGetNumberField(TEXT("with"), Place.With);
				}
			}
			if (const TSharedPtr<FJsonObject>* LiveJson = nullptr; Entry->TryGetObjectField(TEXT("live"), LiveJson))
			{
				FSimAnimalModel& Alive = ImportLives.Add(ModelName);
				const TArray<TSharedPtr<FJsonValue>>* Listed = nullptr;
				if ((*LiveJson)->TryGetArrayField(TEXT("burns"), Listed))
				{
					for (const TSharedPtr<FJsonValue>& FlameValue : *Listed)
					{
						const TSharedPtr<FJsonObject> FlameJson = FlameValue->AsObject();
						FSimLiveFlame& Flame = Alive.LiveFlames.AddDefaulted_GetRef();
						Flame.Bone = FName(*FlameJson->GetStringField(TEXT("bone")));
						FString To;
						if (FlameJson->TryGetStringField(TEXT("to"), To))
						{
							Flame.To = FName(*To);
						}
						Flame.FatCm = 100.0f * static_cast<float>(FlameJson->GetNumberField(TEXT("fat")));
					}
				}
				if ((*LiveJson)->TryGetArrayField(TEXT("arcs"), Listed))
				{
					for (const TSharedPtr<FJsonValue>& BoneValue : *Listed)
					{
						Alive.LiveArcs.Add(FName(*BoneValue->AsString()));
					}
					Alive.LiveArcsASecond = static_cast<float>((*LiveJson)->GetNumberField(TEXT("arcsASecond")));
				}
			}
			if (const TSharedPtr<FJsonObject>* MarksJson = nullptr; Entry->TryGetObjectField(TEXT("marks"), MarksJson))
			{
				ImportMarkSheets.Add(ModelName, FName(*(*MarksJson)->GetStringField(TEXT("sheet"))));
				FSimMarks& Marked = ImportMarks.Add(ModelName);
				const auto Four = [](const TArray<TSharedPtr<FJsonValue>>& From)
				{
					return From.Num() == 4 ? FLinearColor(static_cast<float>(From[0]->AsNumber()), static_cast<float>(From[1]->AsNumber()), static_cast<float>(From[2]->AsNumber()), static_cast<float>(From[3]->AsNumber())) : FLinearColor::White;
				};
				const TArray<TSharedPtr<FJsonValue>>& Kinds = (*MarksJson)->GetArrayField(TEXT("colours"));
				for (int32 K = 0; K < FMath::Min(4, Kinds.Num()); ++K)
				{
					Marked.Colours[K] = Four(Kinds[K]->AsArray());
				}
				Marked.Deep = Four((*MarksJson)->GetArrayField(TEXT("deep")));
				Marked.Rough = Four((*MarksJson)->GetArrayField(TEXT("rough")));
			}
			if (const TSharedPtr<FJsonObject>* ClipRoles = nullptr; Entry->TryGetObjectField(TEXT("clips"), ClipRoles))
			{
				TArray<FString>& Roles = ImportRoles.Add(ModelName);
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*ClipRoles)->Values)
				{
					Roles.Add(Pair.Key);
				}
			}
			// A living animal's roar and call, timed to its clips (the machines' are in mech_sounds.json).
			if (const TArray<TSharedPtr<FJsonValue>>* ClipSounds = nullptr; Entry->TryGetArrayField(TEXT("sounds"), ClipSounds))
			{
				FSimMechSounds& Heard = MechSounds.FindOrAdd(ModelName);
				for (const TSharedPtr<FJsonValue>& HeardValue : *ClipSounds)
				{
					const TSharedPtr<FJsonObject> Ev = HeardValue->AsObject();
					FSimMechClipSound One;
					One.Time = static_cast<float>(Ev->GetNumberField(TEXT("t")));
					One.Cue = Ev->GetStringField(TEXT("cue"));
					if (FString Bone; Ev->TryGetStringField(TEXT("bone"), Bone))
					{
						One.Bone = FName(*Bone);
					}
					Heard.ByRole.FindOrAdd(FName(*Ev->GetStringField(TEXT("role")))).Add(One);
				}
			}
			if (const TSharedPtr<FJsonObject>* Strikes = nullptr; Entry->TryGetObjectField(TEXT("strikeAt"), Strikes))
			{
				TMap<FString, float>& Times = ImportStrikeAt.Add(ModelName);
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Strikes)->Values)
				{
					Times.Add(Pair.Key, static_cast<float>(Pair.Value->AsNumber()));
				}
			}
			if (const TArray<TSharedPtr<FJsonValue>>* ByTool = nullptr; Entry->TryGetArrayField(TEXT("strikes"), ByTool))
			{
				TArray<FString>& Roles = ImportStrikes.Add(ModelName);
				for (const TSharedPtr<FJsonValue>& Role : *ByTool)
				{
					Roles.Add(Role->AsString());
				}
			}
			if (const TArray<TSharedPtr<FJsonValue>>* PartList = nullptr; Entry->TryGetArrayField(TEXT("parts"), PartList))
			{
				TArray<FString>& Paths = ImportParts.Add(ModelName);
				for (const TSharedPtr<FJsonValue>& Part : *PartList)
				{
					Paths.Add(Part->AsString());
				}
			}
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Defs = nullptr;
	if (!Root->TryGetArrayField(TEXT("defs"), Defs))
	{
		return;
	}
	for (const TSharedPtr<FJsonValue>& Value : *Defs)
	{
		const TSharedPtr<FJsonObject> Entry = Value->AsObject();
		if (!Entry.IsValid())
		{
			continue;
		}
		FSimAnimalArt Item;
		Item.Model = FName(*Entry->GetStringField(TEXT("model")));
		Item.Scale = Entry->HasField(TEXT("scale")) ? static_cast<float>(Entry->GetNumberField(TEXT("scale"))) : 1.0f;
		Item.bStandIn = Entry->HasField(TEXT("stand_in")) && Entry->GetBoolField(TEXT("stand_in"));
		if (FString Female; Entry->TryGetStringField(TEXT("femaleModel"), Female))
		{
			Item.FemaleModel = FName(*Female);
			Item.FemaleScale = Entry->HasField(TEXT("femaleScale")) ? static_cast<float>(Entry->GetNumberField(TEXT("femaleScale"))) : Item.Scale;
		}
		if (const TArray<TSharedPtr<FJsonValue>>* More = nullptr; Entry->TryGetArrayField(TEXT("variants"), More))
		{
			for (const TSharedPtr<FJsonValue>& One : *More)
			{
				Item.Variants.Add(FName(*One->AsString()));
			}
		}
		if (const TSharedPtr<FJsonObject>* VaryJson = nullptr; Entry->TryGetObjectField(TEXT("vary"), VaryJson))
		{
			const auto Range = [](const TArray<TSharedPtr<FJsonValue>>& Two)
			{
				return Two.Num() == 2 ? FVector2D(Two[0]->AsNumber(), Two[1]->AsNumber()) : FVector2D(1.0, 1.0);
			};
			const TArray<TSharedPtr<FJsonValue>>* Listed = nullptr;
			if ((*VaryJson)->TryGetArrayField(TEXT("size"), Listed))
			{
				Item.Vary.Size = Range(*Listed);
			}
			if ((*VaryJson)->TryGetArrayField(TEXT("glow"), Listed))
			{
				Item.Vary.Glow = Range(*Listed);
			}
			if (const TSharedPtr<FJsonObject>* BuildJson = nullptr; (*VaryJson)->TryGetObjectField(TEXT("build"), BuildJson))
			{
				for (const auto& Part : (*BuildJson)->Values)
				{
					Item.Vary.Build.Emplace(FString(Part.Key), Range(Part.Value->AsArray()));
				}
			}
			if ((*VaryJson)->TryGetArrayField(TEXT("tint"), Listed))
			{
				for (const TSharedPtr<FJsonValue>& TintJson : *Listed)
				{
					const TArray<TSharedPtr<FJsonValue>>& Rgb = TintJson->AsArray();
					Item.Vary.Tints.Add(Rgb.Num() == 3 ? FLinearColor(static_cast<float>(Rgb[0]->AsNumber()), static_cast<float>(Rgb[1]->AsNumber()), static_cast<float>(Rgb[2]->AsNumber())) : FLinearColor::White);
				}
			}
			if ((*VaryJson)->TryGetArrayField(TEXT("marks"), Listed))
			{
				for (const TSharedPtr<FJsonValue>& MarkJson : *Listed)
				{
					Item.Vary.Marks.Add(Range(MarkJson->AsArray()));
				}
			}
		}
		Art.Add(FName(*Entry->GetStringField(TEXT("def"))), Item);
	}
}

const FSimAnimalModel* USimAnimalSubsystem::GetModelFor(FName DefName, FSimAnimalArt& OutArt)
{
	if (!bArtTried)
	{
		LoadArtTable();
	}
	if (const FSimAnimalArt* Found = Art.Find(DefName))
	{
		OutArt = *Found;
	}
	else
	{
		OutArt = FSimAnimalArt();
		OutArt.Model = AnimalFallbackModel;
		OutArt.bStandIn = true;
		if (!Warned.Contains(DefName))
		{
			Warned.Add(DefName);
			UE_LOG(LogSimAnimals, Display, TEXT("%s has no model in assets/animal_art.json; drawn as a %s"), *DefName.ToString(), AnimalFallbackModel);
		}
	}
	return LoadModel(OutArt.Model);
}

const FSimAnimalModel* USimAnimalSubsystem::GetModelForAnimal(FName DefName, const colony::ThingView& View, FSimAnimalArt& OutArt)
{
	const FSimAnimalModel* Usual = GetModelFor(DefName, OutArt);
	FName Own = OutArt.Model;
	float OwnScale = OutArt.Scale;
	if (View.sex == 1 && !OutArt.FemaleModel.IsNone())
	{
		Own = OutArt.FemaleModel;
		OwnScale = OutArt.FemaleScale;
	}
	else if (const int32 Choices = OutArt.Variants.Num(); Choices > 0)
	{
		const int32 Pick = static_cast<int32>(View.animalLook.variant) % (Choices + 1);
		Own = Pick > 0 ? OutArt.Variants[Pick - 1] : OutArt.Model;
	}
	if (Own == OutArt.Model)
	{
		return Usual;
	}
	if (const FSimAnimalModel* Mine = LoadModel(Own))
	{
		OutArt.Model = Own;
		OutArt.Scale = OwnScale;
		return Mine;
	}
	return LoadModel(OutArt.Model);  // asked again: loading the other one can have moved the usual one in memory
}

void USimAnimalSubsystem::LoadTack(const FString& Name, FSimAnimalModel& Model)
{
	const auto Load = [this, &Name](const TCHAR* Piece)
	{
		USkeletalMesh* Mesh = AnimalLoad<USkeletalMesh>(Name + TEXT("_Tack"), Name + TEXT("_") + Piece);
		if (Mesh)
		{
			KeepAlive.Add(Mesh);
		}
		return Mesh;
	};
	Model.Tack[0] = Load(TEXT("Tack"));
	Model.Tack[1] = Load(TEXT("Tack_Mid"));
	Model.Tack[2] = Load(TEXT("Tack_Far"));
	Model.ReinsHeld = Load(TEXT("Tack_ReinsHeld"));
	Model.ReinsRest = Load(TEXT("Tack_ReinsRest"));
	if (!Model.Tack[0])
	{
		UE_LOG(LogSimAnimals, Warning, TEXT("Model %s has no saddle yet: run the art steps animal-tack and animal-art"), *Name);
		return;
	}
	if (Model.bRideSeat)
	{
		return;
	}
	// A saddle fitted to a body only Unreal has (the elephant) says itself where the rider goes, by bones nothing hangs on.
	const FReferenceSkeleton& Ref = Model.Tack[0]->GetRefSkeleton();
	const auto Point = [&Ref, &Model](const TCHAR* BoneName, FVector& Into, int32& OutParent)
	{
		const int32 Bone = Ref.FindBoneIndex(FName(BoneName));
		if (Bone == INDEX_NONE)
		{
			return false;
		}
		FTransform Rest = FTransform::Identity;
		for (int32 I = Bone; I != INDEX_NONE; I = Ref.GetParentIndex(I))
		{
			Rest = Rest * Ref.GetRefBonePose()[I];
		}
		Into = FRotator(0.0, Model.YawOffset, 0.0).RotateVector(Rest.GetLocation()) * 0.01;
		Into.Y = FMath::Abs(Into.Y);  // told for the right side
		OutParent = Ref.GetParentIndex(Bone);
		return true;
	};
	int32 Back = INDEX_NONE;
	int32 Other = INDEX_NONE;
	Model.bRideSeat = Point(TEXT("Rider_Seat"), Model.RideSeatM, Back) && Point(TEXT("Rider_Foot"), Model.RideFootM, Other) && Point(TEXT("Rider_Hand"), Model.RideHandM, Other);
	if (Model.bRideSeat && Back != INDEX_NONE)
	{
		Model.RideBone = Ref.GetBoneName(Back);
		UE_LOG(LogSimAnimals, Display, TEXT("Model %s: its saddle seats a rider %.2f m up on %s"), *Name, Model.RideSeatM.Z, *Model.RideBone.ToString());
	}
}

const FSimAnimalModel* USimAnimalSubsystem::LoadModel(FName ModelName)
{
	FSimAnimalModel& Model = Models.FindOrAdd(ModelName);
	if (!Model.bLoaded && !Warned.Contains(ModelName))
	{
		const FString Name = ModelName.ToString();
		Model.Mesh = AnimalLoad<USkeletalMesh>(Name, Name);
		for (int32 Part = 0; Part < 32; ++Part)
		{
			USkeletalMesh* Piece = AnimalLoad<USkeletalMesh>(Name, FString::Printf(TEXT("%s_Part%d"), *Name, Part));
			if (!Piece)
			{
				break;
			}
			Model.Parts.Add(Piece);
			KeepAlive.Add(Piece);
		}
		const FString Prefix = Name + TEXT("AnimalArmature_");
		Model.Idle = AnimalLoad<UAnimSequence>(Name, Prefix + TEXT("Idle"));
		Model.Walk = AnimalLoad<UAnimSequence>(Name, Prefix + TEXT("Walk"));
		Model.Gallop = AnimalLoad<UAnimSequence>(Name, Prefix + TEXT("Gallop"));
		Model.Eat = AnimalLoad<UAnimSequence>(Name, Prefix + TEXT("Eating"));
		Model.Death = AnimalLoad<UAnimSequence>(Name, Prefix + TEXT("Death"));
		Model.Attack = AnimalLoad<UAnimSequence>(Name, Prefix + TEXT("Attack"));
		Model.Shoot = AnimalLoad<UAnimSequence>(Name, Prefix + TEXT("Shoot"));
		Model.AttackAlts.Reset();
		Model.AttackAltRoles.Reset();
		for (const TCHAR* Alt : {TEXT("AttackL"), TEXT("AttackStab"), TEXT("AttackBite"), TEXT("AttackSlam")})
		{
			if (UAnimSequence* Clip = AnimalLoad<UAnimSequence>(Name, Prefix + Alt))
			{
				Model.AttackAlts.Add(Clip);
				Model.AttackAltRoles.Add(Alt);
				KeepAlive.Add(Clip);
			}
		}
		Model.Charge = AnimalLoad<UAnimSequence>(Name, Prefix + TEXT("Charge"));
		Model.Burrow = AnimalLoad<UAnimSequence>(Name, Prefix + TEXT("Burrow"));
		Model.Emerge = AnimalLoad<UAnimSequence>(Name, Prefix + TEXT("Emerge"));
		Model.Hit = AnimalLoad<UAnimSequence>(Name, Prefix + TEXT("Hit"));
		// Every other clip role the import has (the Astra machines), by name; the fixed roles above are left out.
		Model.Extra.Reset();
		static const TSet<FString> AnimalFixedRoles = {TEXT("Idle"), TEXT("Walk"), TEXT("Gallop"), TEXT("Eating"), TEXT("Death"),
			TEXT("Attack"), TEXT("Shoot"), TEXT("AttackL"), TEXT("AttackStab"), TEXT("AttackBite"), TEXT("AttackSlam"), TEXT("Charge"),
			TEXT("Burrow"), TEXT("Emerge"), TEXT("Hit")};
		for (const FString& Role : ImportRoles.FindRef(ModelName))
		{
			if (AnimalFixedRoles.Contains(Role))
			{
				continue;
			}
			if (UAnimSequence* Clip = AnimalLoad<UAnimSequence>(Name, Prefix + Role))
			{
				Model.Extra.Add(FName(*Role), Clip);
				KeepAlive.Add(Clip);
			}
		}
		Model.Sounds = MechSounds.FindRef(ModelName);
		Model.StrikeAt = ImportStrikeAt.FindRef(ModelName);
		Model.StrikeByTool = ImportStrikes.FindRef(ModelName);
		if (const TMap<FString, FString>* Paths = ImportAssets.Find(ModelName))
		{
			// A pack already in Unreal's format: the art table names each asset by its path.
			const auto Clip = [Paths](const TCHAR* Role) { return Paths->Contains(Role) ? AnimalLoadPath<UAnimSequence>((*Paths)[Role]) : nullptr; };
			Model.Mesh = Paths->Contains(TEXT("mesh")) ? AnimalLoadPath<USkeletalMesh>((*Paths)[TEXT("mesh")]) : nullptr;
			Model.Idle = Clip(TEXT("Idle"));
			Model.Walk = Clip(TEXT("Walk"));
			Model.Gallop = Clip(TEXT("Gallop"));
			Model.Eat = Clip(TEXT("Eating"));
			Model.Death = Clip(TEXT("Death"));
			Model.Parts.Reset();
			for (const FString& Path : ImportParts.FindRef(ModelName))
			{
				if (USkeletalMesh* Piece = AnimalLoadPath<USkeletalMesh>(Path))
				{
					Model.Parts.Add(Piece);
					KeepAlive.Add(Piece);
				}
			}
		}
		// A model with no walk clip (the free Buffalo_A1) walks on its idle: the body glides, but nothing spins or jerks.
		if (!Model.Walk) { Model.Walk = Model.Idle; }
		if (!Model.Mesh || !Model.Idle)
		{
			UE_LOG(LogSimAnimals, Error, TEXT("Model %s is missing its mesh or idle clip: run the AnimalArt commandlet (assets/animal_art.json)"), *Name);
			Warned.Add(ModelName);
			return nullptr;
		}
		// A clip that is missing falls back on the idle.
		if (!Model.Gallop) { Model.Gallop = Model.Walk; }
		if (!Model.Eat) { Model.Eat = Model.Idle; }
		Model.bHasDeath = Model.Death != nullptr;
		if (!Model.Death) { Model.Death = Model.Idle; }
		if (const FVector3f* Looks = ImportLooks.Find(ModelName))
		{
			Model.YawOffset = Looks->X;
			Model.WalkClipSpeed = FMath::Max(Looks->Y, 10.0f);
			Model.GallopClipSpeed = FMath::Max(Looks->Z, 10.0f);
		}
		// A very heavy animal's own walk (`heavyWalk`, art step `heavy-walk`, docs/design/big-animals.md); the pack's until it is made.
		if (const float* MadeCm = HeavyWalkCm.Find(ModelName))
		{
			if (UAnimSequence* Made = AnimalLoadPath<UAnimSequence>(FString::Printf(TEXT("/Game/Rim3D/Generated/HeavyWalk/%s_HeavyWalk"), *Name)))
			{
				Model.Walk = Made;
				Model.WalkClipSpeed = *MadeCm;
			}
			else
			{
				UE_LOG(LogSimAnimals, Display, TEXT("%s walks on its pack's own clip: its heavy walk isn't made yet (art step heavy-walk)"), *Name);
			}
		}
		if (const FSimAnimalModel* Ride = ImportRides.Find(ModelName))
		{
			Model.bRideSeat = Ride->bRideSeat;
			Model.RideBone = Ride->RideBone;
			Model.RideSeatM = Ride->RideSeatM;
			Model.RideFootM = Ride->RideFootM;
			Model.RideHandM = Ride->RideHandM;
			Model.TrotFrom = Ride->TrotFrom;
			Model.TrotClipSpeed = Ride->TrotClipSpeed;
			Model.GallopFrom = Ride->GallopFrom;
			Model.MouthHead = Ride->MouthHead;
			Model.MouthJaw = Ride->MouthJaw;
			Model.MouthTurnDeg = Ride->MouthTurnDeg;
			Model.MouthTipDeg = Ride->MouthTipDeg;
			Model.MouthLipsM = Ride->MouthLipsM;
			Model.LampBone = Ride->LampBone;
			Model.LampColour = Ride->LampColour;
			Model.LampCandela = Ride->LampCandela;
			Model.LampReachM = Ride->LampReachM;
			Model.bLampSteady = Ride->bLampSteady;
		}
		if (const TArray<FName>* Eyes = ImportGazes.Find(ModelName))
		{
			Model.GazeGreat = (*Eyes)[0];
			Model.GazeEyes = TArray<FName>(Eyes->GetData() + 1, Eyes->Num() - 1);
			Model.bGazeHands = ImportGazeHands.Contains(ModelName);
		}
		if (const FSimAnimalModel* Wet = ImportDrools.Find(ModelName))
		{
			Model.Drool = Wet->Drool;
			Model.DroolRest = Wet->DroolRest;
		}
		if (const FSimAnimalModel* Alive = ImportLives.Find(ModelName))
		{
			Model.LiveFlames = Alive->LiveFlames;
			Model.LiveArcs = Alive->LiveArcs;
			Model.LiveArcsASecond = Alive->LiveArcsASecond;
		}
		if (const FSimMarks* Marked = ImportMarks.Find(ModelName))
		{
			// Without its sheet (the art step monster-marks has not run) it only goes without marks.
			Model.Marks = *Marked;
			const FString Sheet = FString::Printf(TEXT("T_%s_Marks"), *ImportMarkSheets.FindRef(ModelName).ToString());
			Model.Marks.Sheet = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Marks/%s.%s"), *Sheet, *Sheet), nullptr, LOAD_NoWarn | LOAD_Quiet);
			Model.Marks.Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rim3D/Generated/Marks/M_BodyMarks.M_BodyMarks"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Model.Marks.Sheet && Model.Marks.Material)
			{
				KeepAlive.Add(Model.Marks.Sheet);
				KeepAlive.Add(Model.Marks.Material);
			}
			else
			{
				UE_LOG(LogSimAnimals, Display, TEXT("%s: no sheet of marks yet (art step monster-marks)"), *Name);
			}
		}
		if (ImportPacks.Contains(ModelName))
		{
			Model.PackLoad = AnimalLoad<USkeletalMesh>(Name + TEXT("_Packs"), Name + TEXT("_PackLoad"));
			Model.Harness = AnimalLoad<USkeletalMesh>(Name + TEXT("_Packs"), Name + TEXT("_Harness"));
			for (USkeletalMesh* const Worn : {Model.PackLoad.Get(), Model.Harness.Get()})
			{
				if (Worn)
				{
					KeepAlive.Add(Worn);
				}
			}
		}
		if (ImportTacks.Contains(ModelName))
		{
			LoadTack(Name, Model);
		}
		if (const FSimMachineRig* Rig = Rigs.Find(ModelName))
		{
			Model.Rig = *Rig;
		}
		Model.Extent = Model.Mesh->GetBounds().BoxExtent;
		const float NativeLength = FMath::Max(Model.Extent.X, Model.Extent.Y) * 2.0f;
		const float* WantedLength = LengthsCm.Find(ModelName);
		Model.FitScale = WantedLength && NativeLength > 1.0f ? *WantedLength / NativeLength : 1.0f;
		Model.WantedLengthCm = WantedLength ? *WantedLength : 0.0f;
		Model.bFitFromPose = Model.WantedLengthCm > 0.0f && FitFromPose.Contains(ModelName);
		Model.SizeFix = SizeFixes.Contains(ModelName) ? SizeFixes[ModelName] : 1.0f;
		Model.bRecentre = Model.bFitFromPose && Recentred.Contains(ModelName);
		Model.FitScale *= Model.SizeFix;
		Model.bLoaded = true;
		KeepAlive.Add(Model.Mesh);
		KeepAlive.Add(Model.Idle);
		KeepAlive.Add(Model.Walk);
		KeepAlive.Add(Model.Gallop);
		KeepAlive.Add(Model.Eat);
		KeepAlive.Add(Model.Death);
		KeepAlive.Add(Model.Attack);
		KeepAlive.Add(Model.Charge);
		KeepAlive.Add(Model.Burrow);
		KeepAlive.Add(Model.Emerge);
		KeepAlive.Add(Model.Hit);
		KeepAlive.Add(Model.Shoot);
		UE_LOG(LogSimAnimals, Display, TEXT("Model %s loaded: half size %.0f x %.0f x %.0f cm, fitted by %.2f"), *Name, Model.Extent.X, Model.Extent.Y, Model.Extent.Z, Model.FitScale);
	}
	return Model.bLoaded ? &Model : nullptr;
}

bool USimAnimalSubsystem::DrawsMachine(FName DefName)
{
	if (bool* Known = MachineDefs.Find(DefName))
	{
		return *Known;
	}
	if (!bArtTried)
	{
		LoadArtTable();
	}
	FSimAnimalArt Looks;
	const bool bDraws = Art.Contains(DefName) && GetModelFor(DefName, Looks) != nullptr;
	MachineDefs.Add(DefName, bDraws);
	return bDraws;
}

int32 USimAnimalSubsystem::GetModelsLoaded() const
{
	int32 Count = 0;
	for (const TPair<FName, FSimAnimalModel>& Pair : Models)
	{
		Count += Pair.Value.bLoaded ? 1 : 0;
	}
	return Count;
}

ASimAnimalActor* USimAnimalSubsystem::FindAnimal(colony::Entity Thing) const
{
	const USimSubsystem* const Bridge = EventSource.Get();
	if (Bridge && Bridge->IsLookingBeyond() && !bBodiesSwapped)
	{
		const TMap<uint32, TObjectPtr<ASimAnimalActor>>* const Map = BeyondAnimals.Maps.Find(Bridge->GetViewedTile());
		const TObjectPtr<ASimAnimalActor>* const Over = Map ? Map->Find(AnimalKey(Thing)) : nullptr;
		return Over ? Over->Get() : nullptr;
	}
	const TObjectPtr<ASimAnimalActor>* Found = Animals.Find(AnimalKey(Thing));
	return Found ? Found->Get() : nullptr;
}

int32 USimAnimalSubsystem::GetBeyondCount() const
{
	int32 Count = 0;
	for (const TPair<int32, TMap<uint32, TObjectPtr<ASimAnimalActor>>>& Map : BeyondAnimals.Maps)
	{
		Count += Map.Value.Num();
	}
	return Count;
}

void USimAnimalSubsystem::AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector)
{
	USimAnimalSubsystem* const This = CastChecked<USimAnimalSubsystem>(InThis);
	for (TPair<int32, TMap<uint32, TObjectPtr<ASimAnimalActor>>>& Map : This->BeyondAnimals.Maps)
	{
		for (TPair<uint32, TObjectPtr<ASimAnimalActor>>& Pair : Map.Value)
		{
			Collector.AddReferencedObject(Pair.Value, InThis);
		}
	}
	Super::AddReferencedObjects(InThis, Collector);
}

void USimAnimalSubsystem::Deinitialize()
{
	if (USimSubsystem* const Bridge = EventSource.Get())
	{
		Bridge->OnCrossed.Remove(CrossedHandle);
		Bridge->OnPassed.Remove(PassedHandle);
	}
	Super::Deinitialize();
}

void USimAnimalSubsystem::OnCrossed(const FSimCrossing& Crossing)
{
	const USimSubsystem* const Bridge = EventSource.Get();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	// The herds on both sides of the line stay as they are drawn, and the horse under the rider goes along (joined-world.md).
	BeyondAnimals.Cross(Animals, Crossing);
	for (const TPair<colony::Entity, colony::Entity>& P : Crossing.Pawns)
	{
		if (const TObjectPtr<ASimAnimalActor>* const Drawn = Animals.Find(AnimalKey(P.Value)); Drawn && IsValid(*Drawn))
		{
			(*Drawn)->Renumber(P.Value);
		}
	}
	LastSim = Bridge->GetSim();
}

void USimAnimalSubsystem::OnPassed(const FSimPassing& Passing)
{
	const USimSubsystem* const Bridge = EventSource.Get();
	if (!Bridge || Bridge->GetSim() != LastSim)
	{
		return;
	}
	BeyondAnimals.Pass(Animals, Bridge->GetViewedTile(), Passing);
	const TMap<uint32, TObjectPtr<ASimAnimalActor>>* const There = Passing.ToTile == Bridge->GetViewedTile() ? &Animals : BeyondAnimals.Maps.Find(Passing.ToTile);
	if (const TObjectPtr<ASimAnimalActor>* const Drawn = There ? There->Find(AnimalKey(Passing.Now)) : nullptr; Drawn && IsValid(*Drawn))
	{
		(*Drawn)->Renumber(Passing.Now);
	}
}

void USimAnimalSubsystem::RemoveAll()
{
	for (const TPair<uint32, TObjectPtr<ASimAnimalActor>>& Pair : Animals)
	{
		if (IsValid(Pair.Value))
		{
			Pair.Value->Destroy();
		}
	}
	Animals.Reset();
	BeyondAnimals.Clear([](TObjectPtr<ASimAnimalActor>& Body)
	{
		if (IsValid(Body))
		{
			Body->Destroy();
		}
	});
	DetailCounts = FSimAnimalDetailCounts();
}

void USimAnimalSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("animals");
	USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!Bridge || !Bridge->GetSim())
	{
		RemoveAll();
		return;
	}
	// A new sim reuses entity numbers.
	if (Bridge->GetSim() != LastSim)
	{
		RemoveAll();
		LastSim = Bridge->GetSim();
	}

	DrawShown(*Bridge, DeltaTime);
	// The ones over the line, on the joined maps beside this one (docs/design/joined-world.md "Who is over the line").
	BeyondAnimals.Trim(*Bridge, [](TObjectPtr<ASimAnimalActor>& Body)
	{
		if (IsValid(Body))
		{
			Body->Destroy();
		}
	});
	for (const int32 Tile : Bridge->GetBeyondTiles())
	{
		const FSimBeyondLook Look(*Bridge, Tile);
		if (!Look.IsOpen())
		{
			continue;
		}
		Swap(Animals, BeyondAnimals.Maps.FindOrAdd(Tile));
		bBodiesSwapped = true;
		DrawShown(*Bridge, DeltaTime);
		bBodiesSwapped = false;
		Swap(Animals, BeyondAnimals.Maps.FindOrAdd(Tile));
	}

	FVector Camera = FVector::ZeroVector;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
	{
		Camera = PC->PlayerCameraManager->GetCameraLocation();
	}
	AssignDetail(Camera);
}

void USimAnimalSubsystem::DrawShown(USimSubsystem& Source, float DeltaTime)
{
	USimSubsystem* const Bridge = &Source;
	const bool bBeyond = Bridge->IsLookingBeyond();
	const colony::Snapshot& Now = Bridge->GetCurrentSnapshot();
	const colony::Snapshot& Before = Bridge->GetPreviousSnapshot();
	const colony::DefDatabase* Defs = Bridge->GetDefs().get();
	TSet<uint32> Seen;
	for (const colony::ThingView& View : Now.things)
	{
		if (View.category != colony::ThingCategory::Pawn || !Defs || !View.def.valid())
		{
			continue;
		}
		if (View.lifeStage < 0 && !DrawsMachine(FName(UTF8_TO_TCHAR(Defs->get(View.def).defName().c_str()))))
		{
			continue;  // a person (USimPawnSubsystem draws it)
		}
		if (bBeyond && !Bridge->IsInBeyondSight(View))
		{
			continue;
		}
		const uint32 Key = AnimalKey(View.id);
		TObjectPtr<ASimAnimalActor>* Existing = Animals.Find(Key);
		if (!Existing || !IsValid(*Existing))
		{
			FSimAnimalArt Looks;
			const FSimAnimalModel* Model = GetModelForAnimal(FName(UTF8_TO_TCHAR(Defs->get(View.def).defName().c_str())), View, Looks);
			if (!Model)
			{
				continue;  // the log says which model is missing
			}
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			FVector Location;
			Bridge->GetBlendedLocation(View.id, Location);
			ASimAnimalActor* Animal = GetWorld()->SpawnActor<ASimAnimalActor>(Location, FRotator::ZeroRotator, Params);
			Animal->Setup(*Model, Looks.Scale * Looks.Vary.SizeOf(Key), View.id);
			Animal->SetVary(Looks.Vary, Key);
			Existing = &Animals.Add(Key, Animal);
		}
		Seen.Add(Key);
		(*Existing)->UpdateFromSim(*Bridge, View, Before.find(View.id), DeltaTime, Bridge->GetSpeed());
	}
	for (auto It = Animals.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			if (IsValid(It.Value()))
			{
				It.Value()->Destroy();
			}
			It.RemoveCurrent();
		}
	}
}

void USimAnimalSubsystem::AssignDetail(const FVector& CameraLocation)
{
	const double Near = FMath::Square(GAnimalsNearDistance.GetValueOnGameThread() * 100.0);
	const double Mid = FMath::Square(GAnimalsMidDistance.GetValueOnGameThread() * 100.0);
	const double Hide = FMath::Square(GAnimalsHideDistance.GetValueOnGameThread() * 100.0);
	DetailCounts = FSimAnimalDetailCounts();
	const auto Assign = [&](ASimAnimalActor* Animal)
	{
		const double Distance = FVector::DistSquared(Animal->GetActorLocation(), CameraLocation);
		Animal->SetTackDistance(FMath::Sqrt(Distance));
		if (Distance < Near)
		{
			Animal->SetDetail(ESimAnimalDetail::Near);
			++DetailCounts.Near;
		}
		else if (Distance < Mid)
		{
			Animal->SetDetail(ESimAnimalDetail::Mid);
			++DetailCounts.Mid;
		}
		else if (Distance < Hide)
		{
			Animal->SetDetail(ESimAnimalDetail::Far);
			++DetailCounts.Far;
		}
		else
		{
			Animal->SetDetail(ESimAnimalDetail::Hidden);
			++DetailCounts.Hidden;
		}
	};
	for (const TPair<uint32, TObjectPtr<ASimAnimalActor>>& Pair : Animals)
	{
		Assign(Pair.Value);
	}
	for (const TPair<int32, TMap<uint32, TObjectPtr<ASimAnimalActor>>>& Map : BeyondAnimals.Maps)
	{
		for (const TPair<uint32, TObjectPtr<ASimAnimalActor>>& Pair : Map.Value)
		{
			if (IsValid(Pair.Value))
			{
				Assign(Pair.Value);
			}
		}
	}
}
