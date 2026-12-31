#include "GunReloads.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogGunReloads, Log, All);

namespace
{
	/** A hand with a clip to follow is there within this time; without one it takes the whole step. */
	constexpr float GunReloadSnapSeconds = 0.12f;
	/** The share of the time at the pouch in which the hand leaves the gun, and in which it comes back. */
	constexpr float GunReloadLeaveShare = 0.3f;

	using FGunReloadJson = TSharedPtr<FJsonObject>;
	using FGunReloadValues = TArray<TSharedPtr<FJsonValue>>;

	FVector GunReloadVec(const TSharedPtr<FJsonValue>& Value)
	{
		const FGunReloadValues& A = Value->AsArray();
		return A.Num() >= 3 ? FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()) : FVector::ZeroVector;
	}

	void GunReloadReadTrack(const FGunReloadJson& J, GunReloads::FTrack& Out)
	{
		const FGunReloadValues* Values = nullptr;
		if (J->TryGetArrayField(TEXT("t"), Values))
		{
			for (const TSharedPtr<FJsonValue>& V : *Values)
			{
				Out.Times.Add(static_cast<float>(V->AsNumber()));
			}
		}
		if (J->TryGetArrayField(TEXT("p"), Values))
		{
			for (const TSharedPtr<FJsonValue>& V : *Values)
			{
				Out.Places.Add(GunReloadVec(V));
			}
		}
		if (J->TryGetArrayField(TEXT("q"), Values))
		{
			for (const TSharedPtr<FJsonValue>& V : *Values)
			{
				const FGunReloadValues& Q = V->AsArray();
				Out.Turns.Add(Q.Num() >= 4 ? FQuat(Q[0]->AsNumber(), Q[1]->AsNumber(), Q[2]->AsNumber(), Q[3]->AsNumber()).GetNormalized() : FQuat::Identity);
			}
		}
		if (J->TryGetArrayField(TEXT("show"), Values))
		{
			for (const TSharedPtr<FJsonValue>& V : *Values)
			{
				Out.Shown.Add(V->AsNumber() > 0.5);
			}
		}
	}

	void GunReloadReadPlan(const FGunReloadJson& J, const TCHAR* Key, const TCHAR* BodyKey, const GunReloads::FGun& Gun, GunReloads::FPlan& Out)
	{
		const FGunReloadValues* Values = nullptr;
		if (J->TryGetArrayField(Key, Values))
		{
			for (const TSharedPtr<FJsonValue>& V : *Values)
			{
				const FGunReloadJson S = V->AsObject();
				if (!S.IsValid())
				{
					continue;
				}
				GunReloads::FStep Step;
				double Number = 0.0;
				Step.Seconds = S->TryGetNumberField(TEXT("s"), Number) ? FMath::Max(0.01f, static_cast<float>(Number)) : 0.1f;
				FString Text;
				if (S->TryGetStringField(TEXT("clip"), Text))
				{
					Step.Clip = Gun.Clips.IndexOfByPredicate([&Text](const GunReloads::FClip& C) { return C.Name == Text; });
				}
				if (S->TryGetStringField(TEXT("hand"), Text))
				{
					Step.Hand = Text == TEXT("grip") ? GunReloads::EHand::Grip : Text == TEXT("away") ? GunReloads::EHand::Away : GunReloads::EHand::Point;
					Step.Point = Text;
				}
				S->TryGetBoolField(TEXT("loop"), Step.bLoop);
				Step.Need = S->TryGetNumberField(TEXT("need"), Number) ? static_cast<int32>(Number) : 0;
				Step.Source = Out.Steps.Num();
				Out.Steps.Add(MoveTemp(Step));
			}
		}
		if (BodyKey && J->TryGetArrayField(BodyKey, Values))
		{
			for (const TSharedPtr<FJsonValue>& V : *Values)
			{
				const FGunReloadValues& Pair = V->AsArray();
				if (Pair.Num() == 2)
				{
					Out.Body.Add({static_cast<float>(Pair[0]->AsNumber()), Pair[1]->AsString()});
				}
			}
		}
	}

	struct FGunReloadBook
	{
		TMap<FString, GunReloads::FGun> Guns;
		TMap<FString, GunReloads::FBody> Bodies;
	};

	void GunReloadReadGun(const FGunReloadJson& J, GunReloads::FGun& Gun)
	{
		const FGunReloadJson* Object = nullptr;
		const FGunReloadJson* Posed = nullptr;
		J->TryGetObjectField(TEXT("pose"), Posed);
		if (J->TryGetObjectField(TEXT("parts"), Object))
		{
			for (const auto& Pair : (*Object)->Values)
			{
				const FString Name(*Pair.Key);
				Gun.Parts.Add(Name);
				Gun.PartsAtRest.Add(!Posed || !(*Posed)->HasField(Name));
			}
		}
		if (J->TryGetObjectField(TEXT("points"), Object))
		{
			for (const auto& Pair : (*Object)->Values)
			{
				Gun.Points.Add(FString(*Pair.Key), GunReloadVec(Pair.Value));
			}
		}
		if (J->TryGetObjectField(TEXT("clips"), Object))
		{
			for (const auto& Pair : (*Object)->Values)
			{
				const FGunReloadJson C = Pair.Value->AsObject();
				if (!C.IsValid())
				{
					continue;
				}
				GunReloads::FClip& Clip = Gun.Clips.AddDefaulted_GetRef();
				Clip.Name = FString(*Pair.Key);
				Clip.Seconds = static_cast<float>(C->GetNumberField(TEXT("s")));
				const FGunReloadJson* Tracks = nullptr;
				if (C->TryGetObjectField(TEXT("parts"), Tracks))
				{
					for (const auto& Track : (*Tracks)->Values)
					{
						const int32 Part = Gun.Parts.Find(FString(*Track.Key));
						if (Part != INDEX_NONE)
						{
							GunReloadReadTrack(Track.Value->AsObject(), Clip.Parts.Add(Part));
						}
					}
				}
				if (C->TryGetObjectField(TEXT("points"), Tracks))
				{
					for (const auto& Track : (*Tracks)->Values)
					{
						GunReloadReadTrack(Track.Value->AsObject(), Clip.Points.Add(FString(*Track.Key)));
					}
				}
				const FGunReloadValues* Sounds = nullptr;
				if (C->TryGetArrayField(TEXT("sounds"), Sounds))
				{
					for (const TSharedPtr<FJsonValue>& V : *Sounds)
					{
						const FGunReloadValues& At = V->AsArray();
						if (At.Num() == 2)
						{
							Clip.Sounds.Add({static_cast<float>(At[0]->AsNumber()), At[1]->AsString()});
						}
					}
				}
			}
		}
		Gun.LastShot = Gun.Clips.IndexOfByPredicate([](const GunReloads::FClip& C) { return C.Name == TEXT("FireLast"); });
		Gun.BoltPart = Gun.Points.Contains(TEXT("G_BoltHandle")) ? Gun.Parts.Find(TEXT("Bolt")) : INDEX_NONE;
		J->TryGetStringField(TEXT("drop"), Gun.Drop);
		GunReloadReadPlan(J, TEXT("tactical"), TEXT("tacticalBody"), Gun, Gun.Tactical);
		GunReloadReadPlan(J, TEXT("empty"), TEXT("emptyBody"), Gun, Gun.Empty);
		GunReloadReadPlan(J, TEXT("cycle"), nullptr, Gun, Gun.Cycle);
	}

	const FGunReloadBook& GunReloadBook()
	{
		static FGunReloadBook Book;
		static bool bRead = false;
		if (bRead)
		{
			return Book;
		}
		bRead = true;
		FString Text;
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../assets/gun_reloads.json")));
		FGunReloadJson Root;
		if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			UE_LOG(LogGunReloads, Error, TEXT("Cannot read %s: reloads show the body's motion only"), *File);
			return Book;
		}
		const FGunReloadJson* Object = nullptr;
		if (Root->TryGetObjectField(TEXT("guns"), Object))
		{
			for (const auto& Pair : (*Object)->Values)
			{
				if (const FGunReloadJson J = Pair.Value->AsObject(); J.IsValid())
				{
					GunReloadReadGun(J, Book.Guns.Add(FString(*Pair.Key)));
				}
			}
		}
		if (Root->TryGetObjectField(TEXT("bodies"), Object))
		{
			for (const auto& Pair : (*Object)->Values)
			{
				const FGunReloadJson J = Pair.Value->AsObject();
				if (!J.IsValid())
				{
					continue;
				}
				GunReloads::FBody& Body = Book.Bodies.Add(FString(*Pair.Key));
				J->TryGetStringField(TEXT("clip"), Body.Clip);
				const FGunReloadValues* Loop = nullptr;
				if (J->TryGetArrayField(TEXT("loop"), Loop) && Loop->Num() == 2)
				{
					Body.bLoops = true;
					Body.LoopFrom = static_cast<float>((*Loop)[0]->AsNumber());
					Body.LoopTo = static_cast<float>((*Loop)[1]->AsNumber());
				}
				for (const TCHAR* Mark : {TEXT("start"), TEXT("grab"), TEXT("pouch"), TEXT("in"), TEXT("act"), TEXT("end")})
				{
					if (double At = 0.0; J->TryGetNumberField(Mark, At))
					{
						Body.Marks.Add(Mark, static_cast<float>(At));
					}
				}
			}
		}
		UE_LOG(LogGunReloads, Display, TEXT("%d guns with their own reload, %d body motions"), Book.Guns.Num(), Book.Bodies.Num());
		return Book;
	}

	/** The key at or after Time, and how far from the one before it. */
	int32 GunReloadKeyAt(const TArray<float>& Times, float Time, float& OutShare)
	{
		OutShare = 1.0f;
		for (int32 I = 0; I < Times.Num(); ++I)
		{
			if (Times[I] >= Time)
			{
				OutShare = I == 0 ? 1.0f : (Time - Times[I - 1]) / FMath::Max(Times[I] - Times[I - 1], 0.001f);
				return I;
			}
		}
		return Times.Num() - 1;
	}

	/** Whether this step has the hand that holds the gun at the bolt. */
	bool GunReloadBoltStep(const GunReloads::FGun& Gun, const GunReloads::FStep& Step)
	{
		if (Gun.BoltPart == INDEX_NONE || (Step.Hand == GunReloads::EHand::Point && Step.Point != TEXT("G_BoltHandle")) || Step.Hand == GunReloads::EHand::Away)
		{
			return false;
		}
		return Step.Hand == GunReloads::EHand::Point || (Gun.Clips.IsValidIndex(Step.Clip) && Gun.Clips[Step.Clip].Parts.Contains(Gun.BoltPart));
	}

	/** Where a step has the other hand at `Time` seconds into it, and whether that is its own grip. */
	FVector GunReloadHandOf(const GunReloads::FGun& Gun, const GunReloads::FStep& Step, float Time, const FVector& GripAt, bool& bOutGrip)
	{
		bOutGrip = Step.Hand != GunReloads::EHand::Point || Step.Point == TEXT("G_BoltHandle");
		const FString Name = bOutGrip ? FString(TEXT("G_Off")) : Step.Point;
		const FVector* Rest = Gun.Points.Find(Name);
		const GunReloads::FTrack* Track = Gun.Clips.IsValidIndex(Step.Clip) ? Gun.Clips[Step.Clip].Points.Find(Name) : nullptr;
		if (bOutGrip)
		{
			// The hand's own place on this gun, moved as the marked grip moves (a pump).
			return Track && Rest ? GripAt + Track->PlaceAt(Time) - *Rest : GripAt;
		}
		return Track ? Track->PlaceAt(Time) : Rest ? *Rest : GripAt;
	}
}

FVector GunReloads::FTrack::PlaceAt(float Time) const
{
	float Share = 1.0f;
	const int32 I = GunReloadKeyAt(this->Times, Time, Share);
	if (!Places.IsValidIndex(I))
	{
		return FVector::ZeroVector;
	}
	return I == 0 ? Places[0] : FMath::Lerp(Places[I - 1], Places[I], static_cast<double>(Share));
}

FQuat GunReloads::FTrack::TurnAt(float Time) const
{
	float Share = 1.0f;
	const int32 I = GunReloadKeyAt(this->Times, Time, Share);
	if (!Turns.IsValidIndex(I))
	{
		return FQuat::Identity;
	}
	return I == 0 ? Turns[0] : FQuat::Slerp(Turns[I - 1], Turns[I], Share);
}

bool GunReloads::FTrack::ShownAt(float Time) const
{
	bool bShown = Shown.IsEmpty() || Shown[0];
	for (int32 I = 0; I < this->Times.Num() && I < Shown.Num() && this->Times[I] <= Time + 0.001f; ++I)
	{
		bShown = Shown[I];
	}
	return bShown;
}

const GunReloads::FGun* GunReloads::Find(const FString& Def)
{
	return GunReloadBook().Guns.Find(Def);
}

const GunReloads::FBody* GunReloads::FindBody(const FString& Family)
{
	return GunReloadBook().Bodies.Find(Family);
}

void GunReloads::Expand(const FPlan& Plan, int32 Missing, TArray<FStep>& Out, float& OutSeconds)
{
	Out.Reset();
	OutSeconds = 0.0f;
	const int32 Rounds = FMath::Clamp(Missing, 1, 200);
	for (const FStep& Step : Plan.Steps)
	{
		if (Step.Need > Rounds)
		{
			continue;
		}
		for (int32 I = 0; I < (Step.bLoop ? Rounds : 1); ++I)
		{
			Out.Add(Step);
			OutSeconds += Step.Seconds;
		}
	}
}

bool GunReloads::UsesBoltHand(const FGun& Gun, const TArray<FStep>& Steps)
{
	return Steps.ContainsByPredicate([&Gun](const FStep& Step) { return GunReloadBoltStep(Gun, Step); });
}

bool GunReloads::IsBoltStep(const FGun& Gun, const FStep& Step)
{
	return GunReloadBoltStep(Gun, Step);
}

void GunReloads::HandPlaces(const FGun& Gun, const TArray<FStep>& Steps, const FVector& GripAt, TArray<FVector>& Out)
{
	Out.Reset();
	for (const FStep& Step : Steps)
	{
		if (Step.Hand != EHand::Point)
		{
			continue;
		}
		for (const float At : {0.0f, Step.Seconds})
		{
			bool bGrip = false;
			const FVector Place = GunReloadHandOf(Gun, Step, At, GripAt, bGrip);
			if (!bGrip)
			{
				Out.AddUnique(Place);
			}
		}
	}
}

void GunReloads::Evaluate(const FGun& Gun, const TArray<FStep>& Steps, bool bRanDry, float Time, const FVector& GripAt, FPose& Out)
{
	Out.Parts.SetNum(Gun.Parts.Num());
	for (int32 I = 0; I < Gun.Parts.Num(); ++I)
	{
		Out.Parts[I].Pose = FTransform::Identity;
		Out.Parts[I].bShown = Gun.PartsAtRest[I];
	}
	const auto Apply = [&Out](const FClip& Clip, float At)
	{
		// A part a clip says nothing of stays where the one before left it.
		for (const TPair<int32, FTrack>& Track : Clip.Parts)
		{
			FPart& Part = Out.Parts[Track.Key];
			Part.Pose = FTransform(Track.Value.TurnAt(At), Track.Value.PlaceAt(At));
			Part.bShown = Track.Value.ShownAt(At);
		}
	};
	if (bRanDry && Gun.Clips.IsValidIndex(Gun.LastShot))
	{
		Apply(Gun.Clips[Gun.LastShot], Gun.Clips[Gun.LastShot].Seconds);
	}
	Out.HandOn = 1.0f;
	Out.HandAt = GripAt;
	Out.GripShare = 1.0f;
	Out.BoltHand = 0.0f;
	Out.Step = INDEX_NONE;
	Out.StepShare = 0.0f;
	float Start = 0.0f;
	FVector Before = GripAt;
	bool bBeforeGrip = true;
	bool bBeforeAway = false;
	bool bBeforeBolt = false;
	for (int32 I = 0; I < Steps.Num(); ++I)
	{
		const FStep& Step = Steps[I];
		const float In = Time - Start;
		if (I > 0 && In < 0.0f)
		{
			break;
		}
		const float At = FMath::Clamp(In, 0.0f, Step.Seconds);
		if (Gun.Clips.IsValidIndex(Step.Clip))
		{
			Apply(Gun.Clips[Step.Clip], FMath::Min(At, Gun.Clips[Step.Clip].Seconds));
		}
		const bool bNow = In <= Step.Seconds || I + 1 == Steps.Num();
		const bool bBolt = GunReloadBoltStep(Gun, Step);
		if (bNow)
		{
			Out.Step = I;
			Out.StepShare = At / Step.Seconds;
			const float Reach = Step.Clip != INDEX_NONE ? FMath::Min(GunReloadSnapSeconds, Step.Seconds) : Step.Seconds;
			const float Ease = FMath::SmoothStep(0.0f, 1.0f, At / FMath::Max(Reach, 0.01f));
			if (Step.Hand == EHand::Away)
			{
				// Off the gun to the pouch, and back to where the next step wants it.
				const float Leave = 1.0f - FMath::SmoothStep(0.0f, GunReloadLeaveShare, Out.StepShare);
				const float Back = FMath::SmoothStep(1.0f - GunReloadLeaveShare, 1.0f, Out.StepShare);
				bool bNextGrip = true;
				const FVector Next = Steps.IsValidIndex(I + 1) ? GunReloadHandOf(Gun, Steps[I + 1], 0.0f, GripAt, bNextGrip) : GripAt;
				const bool bBack = Out.StepShare > 0.5f;
				Out.HandOn = bBack ? Back : (bBeforeAway ? 0.0f : Leave);
				Out.HandAt = bBack ? Next : Before;
				Out.GripShare = (bBack ? bNextGrip : bBeforeGrip) ? 1.0f : 0.0f;
			}
			else
			{
				bool bGrip = true;
				const FVector To = GunReloadHandOf(Gun, Step, At, GripAt, bGrip);
				const float Share = bBeforeAway ? 1.0f : Ease;
				Out.HandAt = FMath::Lerp(Before, To, static_cast<double>(Share));
				Out.GripShare = FMath::Lerp(bBeforeGrip ? 1.0f : 0.0f, bGrip ? 1.0f : 0.0f, Share);
			}
			if (bBolt || bBeforeBolt)
			{
				Out.BoltHand = bBolt && bBeforeBolt ? 1.0f : bBolt ? Ease : 1.0f - Ease;
			}
		}
		if (bNow)
		{
			break;
		}
		bBeforeAway = Step.Hand == EHand::Away;
		if (!bBeforeAway)
		{
			Before = GunReloadHandOf(Gun, Step, Step.Seconds, GripAt, bBeforeGrip);
		}
		bBeforeBolt = bBolt;
		Start += Step.Seconds;
	}
	if (Out.BoltHand > 0.0f)
	{
		Out.BoltAt = Out.Parts[Gun.BoltPart].Pose.TransformPosition(Gun.Points.FindRef(TEXT("G_BoltHandle")));
		if (Out.Step + 1 == Steps.Num())
		{
			Out.BoltHand *= 1.0f - FMath::SmoothStep(0.85f, 1.0f, Out.StepShare);  // back on the trigger as it ends
		}
	}
}

float GunReloads::BodyTime(const FBody& Body, const FPlan& Plan, float Time, float Seconds)
{
	if (Body.bLoops)
	{
		return Body.LoopFrom + FMath::Fmod(FMath::Max(Time, 0.0f), FMath::Max(Body.LoopTo - Body.LoopFrom, 0.1f));
	}
	const float From = Body.Marks.FindRef(TEXT("start"));
	if (Plan.Body.IsEmpty())
	{
		return FMath::Lerp(From, Body.Marks.FindRef(TEXT("end")), FMath::Clamp(Time / FMath::Max(Seconds, 0.1f), 0.0f, 1.0f));
	}
	float KeyAt = 0.0f;
	float ClipAt = From;
	for (const FBodyKey& Key : Plan.Body)
	{
		const float To = Body.Marks.FindRef(Key.Mark);
		if (Time <= Key.At)
		{
			return FMath::Lerp(ClipAt, To, FMath::Clamp((Time - KeyAt) / FMath::Max(Key.At - KeyAt, 0.01f), 0.0f, 1.0f));
		}
		KeyAt = Key.At;
		ClipAt = To;
	}
	return ClipAt;
}

bool GunReloads::IsCarried(const FString& Part)
{
	return Part.StartsWith(TEXT("Magazine")) || Part.StartsWith(TEXT("Round")) || Part.StartsWith(TEXT("Clip")) || Part.StartsWith(TEXT("Belt"));
}
