#include "PawnFaceMocap.h"

#include "KinArt.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "PawnExpressions.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogFaceMocap, Log, All);

const FPawnFaceMocapLibrary& FPawnFaceMocapLibrary::Get()
{
	static FPawnFaceMocapLibrary Library;
	static bool bLoaded = false;
	if (!bLoaded)
	{
		bLoaded = true;
		Library.Load();
	}
	return Library;
}

bool FPawnFaceMocapLibrary::HasDirectShapes(const USkeletalMesh* Mesh)
{
	static const FName Probe(TEXT("Face_AK_jawOpen"));
	return Mesh && Mesh->FindMorphTarget(Probe) != nullptr;
}

bool FPawnFaceMocapLibrary::HasMetaHumanShapes(const USkeletalMesh* Mesh)
{
	static const FName MhProbe(TEXT("Face_MH_jawOpen"));
	return Mesh && Mesh->FindMorphTarget(MhProbe) != nullptr;
}

void FPawnFaceMocapLibrary::ToMetaHumanShapes(const USkeletalMesh* Mesh, TMap<FName, float>& Weights) const
{
	if (!CanDrive() || !HasMetaHumanShapes(Mesh))
	{
		return;
	}
	for (int32 c = 0; c < Channels; ++c)
	{
		float Value = 0.0f;
		if (!Weights.RemoveAndCopyValue(Direct[c], Value))
		{
			continue;
		}
		// MetaHuman's mapping has no pose for a few curves (mouthClose): those keep the faceunits shape.
		if (!Mesh->FindMorphTarget(DirectMh[c]))
		{
			Weights.Add(Direct[c], Value);
			continue;
		}
		Weights.FindOrAdd(DirectMh[c]) += Value / FMath::Max(Gain[c], 0.01f) * MhGain[c];
	}
}

bool FPawnFaceMocapLibrary::HasMetaHumanRig(const USkeletalMesh* Mesh)
{
	static const FName RigProbe(TEXT("Face_MR_jawOpen"));
	return Mesh && Mesh->FindMorphTarget(RigProbe) != nullptr;
}

void FPawnFaceMocapLibrary::RigControlsFor(const TMap<FName, float>& Weights, const TArray<float>* Extra, TArray<float>& Out) const
{
	Out.Init(0.0f, RigControls.Num());
	for (int32 c = 0; c < Channels; ++c)
	{
		const float* Value = RigArkit[c].IsEmpty() ? nullptr : Weights.Find(Direct[c]);
		if (!Value)
		{
			continue;
		}
		// The curve as made (the faceunits gain taken back off), at MetaHuman's own strength.
		const float Curve = *Value / FMath::Max(Gain[c], 0.01f) * MhGain[c];
		for (const TPair<int32, float>& Control : RigArkit[c])
		{
			Out[Control.Key] += Curve * Control.Value;
		}
	}
	if (Extra && Extra->Num() == Out.Num())
	{
		for (int32 i = 0; i < Out.Num(); ++i)
		{
			Out[i] += (*Extra)[i];
		}
	}
	// RigLogic clamps its raw controls to 0..1.
	for (int32 i = 0; i < Out.Num(); ++i)
	{
		Out[i] = RigControls[i].bTurnsEye ? 0.0f : FMath::Clamp(Out[i], 0.0f, 1.0f);
	}
}

void FPawnFaceMocapLibrary::ToMetaHumanRig(const USkeletalMesh* Mesh, TMap<FName, float>& Weights, const TArray<float>* Extra) const
{
	if (!CanDrive() || !HasRig() || !HasMetaHumanRig(Mesh))
	{
		ToMetaHumanShapes(Mesh, Weights);
		return;
	}
	TArray<float> Controls;
	RigControlsFor(Weights, Extra, Controls);
	// The curves MetaHuman's mapping moves are now its controls; the rest (mouthClose) keep their faceunits shape.
	for (int32 c = 0; c < Channels; ++c)
	{
		if (!RigArkit[c].IsEmpty())
		{
			Weights.Remove(Direct[c]);
		}
	}
	for (int32 i = 0; i < Controls.Num(); ++i)
	{
		const float X = Controls[i];
		if (X <= 0.0f)
		{
			continue;
		}
		const FRigControl& Control = RigControls[i];
		if (!Control.Morph.IsNone())
		{
			Weights.FindOrAdd(Control.Morph) += X;
		}
		// In-between: the arc's bow at half (shape made at 0.5 minus half the full shape), 4x(1-x) of it, so the
		// control is exact at 0, 0.5 and 1 and follows the arc between.
		if (!Control.Between.IsNone())
		{
			Weights.FindOrAdd(Control.Between) += 4.0f * X * (1.0f - X);
		}
	}
	// Corrective expressions, as RigLogic works them out: the product of each input control times its weight.
	for (const FRigPsd& Psd : RigPsds)
	{
		float Value = 1.0f;
		for (const TPair<int32, float>& In : Psd.In)
		{
			Value *= Controls[In.Key] * In.Value;
			if (Value <= 0.0f)
			{
				break;
			}
		}
		Value = FMath::Clamp(Value, 0.0f, 1.0f);
		if (Value > 0.0f)
		{
			Weights.FindOrAdd(Psd.Morph) += Value;
		}
	}
	// Two controls turning the same joint: the arc's correction for both together.
	for (const FRigCross& Cross : RigCross)
	{
		const float Value = Controls[Cross.A] * Controls[Cross.B];
		if (Value > 0.0f)
		{
			Weights.FindOrAdd(Cross.Morph) += Value;
		}
	}
}

void FPawnFaceMocapLibrary::LoadRig(const FString& Folder)
{
	FString RigText;
	TSharedPtr<FJsonObject> RigJson;
	if (!FFileHelper::LoadFileToString(RigText, *(Folder / TEXT("mh_rig.json"))) ||
		!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(RigText), RigJson) || !RigJson.IsValid())
	{
		UE_LOG(LogFaceMocap, Display, TEXT("No mh_rig.json in %s: the full MetaHuman face rig is off"), *Folder);
		return;
	}
	for (const TSharedPtr<FJsonValue>& Value : RigJson->GetArrayField(TEXT("controls")))
	{
		const TSharedPtr<FJsonObject> Object = Value->AsObject();
		FRigControl Control;
		if (Object.IsValid())
		{
			const FString Name = Object->GetStringField(TEXT("name"));
			Control.bTurnsEye = Name.Contains(TEXT("eyeLook"));
			if (Object->GetBoolField(TEXT("shape")))
			{
				Control.Morph = FName(*(TEXT("Face_MR_") + Name));
			}
			bool bBetween = false;
			if (Object->TryGetBoolField(TEXT("between"), bBetween) && bBetween)
			{
				Control.Between = FName(*(TEXT("Face_MI_") + Name));
			}
		}
		RigControls.Add(Control);
	}
	const int32 Count = RigControls.Num();
	const auto Pairs = [Count](const TArray<TSharedPtr<FJsonValue>>& List, TArray<TPair<int32, float>>& Out)
	{
		for (const TSharedPtr<FJsonValue>& Pair : List)
		{
			const TArray<TSharedPtr<FJsonValue>>& Two = Pair->AsArray();
			if (Two.Num() == 2)
			{
				const int32 Index = static_cast<int32>(Two[0]->AsNumber());
				if (Index >= 0 && Index < Count)
				{
					Out.Add({Index, static_cast<float>(Two[1]->AsNumber())});
				}
			}
		}
	};
	const TSharedPtr<FJsonObject>* Arkit = nullptr;
	if (RigJson->TryGetObjectField(TEXT("arkit"), Arkit))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Curve : (*Arkit)->Values)
		{
			const int32 Channel = ChannelNames.IndexOfByKey(Curve.Key);
			if (Channel != INDEX_NONE)
			{
				Pairs(Curve.Value->AsArray(), RigArkit[Channel]);
			}
		}
	}
	for (const TSharedPtr<FJsonValue>& Value : RigJson->GetArrayField(TEXT("psd")))
	{
		const TSharedPtr<FJsonObject> Object = Value->AsObject();
		if (!Object.IsValid())
		{
			continue;
		}
		FRigPsd Psd;
		Psd.Morph = FName(*FString::Printf(TEXT("Face_MC_%d"), static_cast<int32>(Object->GetNumberField(TEXT("n")))));
		Pairs(Object->GetArrayField(TEXT("in")), Psd.In);
		if (!Psd.In.IsEmpty())
		{
			RigPsds.Add(MoveTemp(Psd));
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* CrossList = nullptr;
	if (RigJson->TryGetArrayField(TEXT("cross"), CrossList))
	{
		for (const TSharedPtr<FJsonValue>& Value : *CrossList)
		{
			const TSharedPtr<FJsonObject> Object = Value->AsObject();
			if (!Object.IsValid())
			{
				continue;
			}
			FRigCross Cross;
			Cross.A = static_cast<int32>(Object->GetNumberField(TEXT("a")));
			Cross.B = static_cast<int32>(Object->GetNumberField(TEXT("b")));
			Cross.Morph = FName(*(TEXT("Face_MX_") + Object->GetStringField(TEXT("name"))));
			if (Cross.A >= 0 && Cross.A < Count && Cross.B >= 0 && Cross.B < Count)
			{
				RigCross.Add(Cross);
			}
		}
	}
	// What the curves lost on MetaHuman's own takes (by clip name), a signed byte per control per frame.
	FString ClipsText;
	TSharedPtr<FJsonObject> ClipsJson;
	if (FFileHelper::LoadFileToString(ClipsText, *(Folder / TEXT("mh_rig_clips.json"))) &&
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ClipsText), ClipsJson) && ClipsJson.IsValid() &&
		static_cast<int32>(ClipsJson->GetNumberField(TEXT("controls"))) == Count)
	{
		TMap<FString, int32> ByName;
		for (int32 i = 0; i < Clips.Num(); ++i)
		{
			ByName.Add(Clips[i].Name, i);
		}
		int32 Matched = 0;
		for (const TSharedPtr<FJsonValue>& Value : ClipsJson->GetArrayField(TEXT("clips")))
		{
			const TSharedPtr<FJsonObject> Object = Value->AsObject();
			const int32* Index = Object.IsValid() ? ByName.Find(Object->GetStringField(TEXT("name"))) : nullptr;
			TArray<uint8> Bytes;
			if (!Index || !FBase64::Decode(Object->GetStringField(TEXT("data")), Bytes) || Bytes.Num() != Clips[*Index].Frames * Count)
			{
				continue;
			}
			Clips[*Index].Rig.SetNumUninitialized(Bytes.Num());
			FMemory::Memcpy(Clips[*Index].Rig.GetData(), Bytes.GetData(), Bytes.Num());
			++Matched;
		}
		UE_LOG(LogFaceMocap, Display, TEXT("MetaHuman face rig: %d controls, %d correctives, %d takes with their own controls"), Count, RigPsds.Num(), Matched);
	}
}

void FPawnFaceMocapLibrary::Load()
{
	for (int32 c = 0; c < Channels; ++c)
	{
		Quiet[c] = 1.0f;
		Gain[c] = 1.0f;
		MhGain[c] = 1.0f;
	}
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/face_mocap"));
	FString ClipsText;
	FString MapText;
	if (!FFileHelper::LoadFileToString(ClipsText, *(Folder / TEXT("clips.json"))) || !FFileHelper::LoadFileToString(MapText, *(Folder / TEXT("arkit_map.json"))))
	{
		UE_LOG(LogFaceMocap, Warning, TEXT("No facial capture in %s: faces stay still apart from fight faces"), *Folder);
		return;
	}
	TSharedPtr<FJsonObject> ClipsJson;
	TSharedPtr<FJsonObject> MapJson;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ClipsText), ClipsJson) || !ClipsJson.IsValid() ||
		!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(MapText), MapJson) || !MapJson.IsValid())
	{
		UE_LOG(LogFaceMocap, Warning, TEXT("Facial capture files in %s could not be read"), *Folder);
		return;
	}
	Fps = static_cast<float>(ClipsJson->GetNumberField(TEXT("fps")));
	for (const TSharedPtr<FJsonValue>& Name : ClipsJson->GetArrayField(TEXT("channels")))
	{
		ChannelNames.Add(Name->AsString());
	}
	if (ChannelNames.Num() != Channels || Fps <= 0.0f)
	{
		UE_LOG(LogFaceMocap, Warning, TEXT("clips.json has %d curves at %.0f fps (wanted %d)"), ChannelNames.Num(), Fps, Channels);
		ChannelNames.Reset();
		return;
	}
	for (int32 c = 0; c < Channels; ++c)
	{
		Direct[c] = DirectMorph(ChannelNames[c]);
		DirectSet.Add(Direct[c]);
		DirectMh[c] = MetaHumanMorph(ChannelNames[c]);
		DirectSet.Add(DirectMh[c]);
		for (int32 Kin = 1; Kin < KinCount; ++Kin)
		{
			DirectSet.Add(KinFaceUnit(Kin, Direct[c]));
		}
	}
	const auto AddClips = [this](const FJsonObject& Json, bool bWhole)
	{
		for (const TSharedPtr<FJsonValue>& Value : Json.GetArrayField(TEXT("clips")))
		{
			const TSharedPtr<FJsonObject> Object = Value->AsObject();
			if (!Object.IsValid())
			{
				continue;
			}
			FClip Clip;
			Clip.Name = Object->GetStringField(TEXT("name"));
			Clip.Emotion = FName(*Object->GetStringField(TEXT("emotion")));
			Clip.Frames = static_cast<int32>(Object->GetNumberField(TEXT("frames")));
			Clip.bWhole = bWhole;
			if (!FBase64::Decode(Object->GetStringField(TEXT("data")), Clip.Data) || Clip.Frames < 2 || Clip.Data.Num() != Clip.Frames * Channels)
			{
				UE_LOG(LogFaceMocap, Warning, TEXT("Clip %s is broken (%d bytes for %d frames)"), *Clip.Name, Clip.Data.Num(), Clip.Frames);
				continue;
			}
			ByEmotion.FindOrAdd(Clip.Emotion).Add(Clips.Num());
			Clips.Add(MoveTemp(Clip));
		}
	};
	AddClips(*ClipsJson, false);
	// MetaHuman's own emotion loops as ARKit curves (tools/makehuman/mh_expressions.py), emotions "mh_<emotion>": played
	// instead of the capture's by a person with "MetaHuman expressions" ticked (MetaHumanEmotion). Same channels and fps.
	FString MhText;
	TSharedPtr<FJsonObject> MhJson;
	if (FFileHelper::LoadFileToString(MhText, *(Folder / TEXT("mh_clips.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(MhText), MhJson) && MhJson.IsValid())
	{
		TArray<FString> MhChannels;
		for (const TSharedPtr<FJsonValue>& Name : MhJson->GetArrayField(TEXT("channels")))
		{
			MhChannels.Add(Name->AsString());
		}
		if (MhChannels == ChannelNames && FMath::IsNearlyEqual(static_cast<float>(MhJson->GetNumberField(TEXT("fps"))), Fps))
		{
			AddClips(*MhJson, true);
		}
		else
		{
			UE_LOG(LogFaceMocap, Warning, TEXT("mh_clips.json has other curves or fps than clips.json; MetaHuman expressions are off"));
		}
	}
	const TSharedPtr<FJsonObject>* Map = nullptr;
	if (MapJson->TryGetObjectField(TEXT("map"), Map))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Curve : (*Map)->Values)
		{
			const int32 Channel = ChannelNames.IndexOfByKey(Curve.Key);
			const TSharedPtr<FJsonObject> Targets = Curve.Value->AsObject();
			if (Channel == INDEX_NONE || !Targets.IsValid())
			{
				continue;
			}
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Target : Targets->Values)
			{
				const int32 Morph = Morphs.AddUnique(FName(*Target.Key));
				Drives[Channel].Add({Morph, static_cast<float>(Target.Value->AsNumber())});
			}
		}
	}
	const TSharedPtr<FJsonObject>* QuietJson = nullptr;
	if (MapJson->TryGetObjectField(TEXT("quiet"), QuietJson))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Curve : (*QuietJson)->Values)
		{
			const int32 Channel = ChannelNames.IndexOfByKey(Curve.Key);
			if (Channel != INDEX_NONE)
			{
				Quiet[Channel] = static_cast<float>(Curve.Value->AsNumber());
			}
		}
	}
	const TSharedPtr<FJsonObject>* GainJson = nullptr;
	if (MapJson->TryGetObjectField(TEXT("gain"), GainJson))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Curve : (*GainJson)->Values)
		{
			const int32 Channel = ChannelNames.IndexOfByKey(Curve.Key);
			if (Channel != INDEX_NONE)
			{
				Gain[Channel] = static_cast<float>(Curve.Value->AsNumber());
			}
		}
	}
	double GainAll = 1.0;
	if (MapJson->TryGetNumberField(TEXT("gainAll"), GainAll))
	{
		for (float& G : Gain)
		{
			G *= static_cast<float>(GainAll);
		}
	}
	// MetaHuman's face shapes: its rig's full move at curve 1, so no faceunits boost; "mhGain" per curve and "mhGainAll"
	// tune them apart from the faceunits gains.
	const TSharedPtr<FJsonObject>* MhGainJson = nullptr;
	if (MapJson->TryGetObjectField(TEXT("mhGain"), MhGainJson))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Curve : (*MhGainJson)->Values)
		{
			const int32 Channel = ChannelNames.IndexOfByKey(Curve.Key);
			if (Channel != INDEX_NONE)
			{
				MhGain[Channel] = static_cast<float>(Curve.Value->AsNumber());
			}
		}
	}
	double MhGainAll = 1.0;
	if (MapJson->TryGetNumberField(TEXT("mhGainAll"), MhGainAll))
	{
		for (float& G : MhGain)
		{
			G *= static_cast<float>(MhGainAll);
		}
	}
	double Capture = 1.0;
	if (MapJson->TryGetNumberField(TEXT("captureGain"), Capture))
	{
		CaptureGain = FMath::Clamp(static_cast<float>(Capture), 0.0f, 3.0f);
	}
	double MaxWeight = MaxDirect;
	if (MapJson->TryGetNumberField(TEXT("maxWeight"), MaxWeight))
	{
		MaxDirect = FMath::Clamp(static_cast<float>(MaxWeight), 0.5f, 3.0f);
	}
	LoadRig(Folder);
	UE_LOG(LogFaceMocap, Display, TEXT("Facial capture: %d clips in %d emotions, %d morphs driven"), Clips.Num(), ByEmotion.Num(), Morphs.Num());
}

void FPawnFacePlayer::Tick(float Delta, FName WantEmotion, bool bWantTalking, FRandomStream& Random)
{
	const FPawnFaceMocapLibrary& Library = FPawnFaceMocapLibrary::Get();
	if (!Library.IsLoaded())
	{
		return;
	}
	const TArray<int32>* Choices = Library.ByEmotion.Find(WantEmotion);
	if (!Choices || Choices->IsEmpty())
	{
		WantEmotion = TEXT("neutral");
		Choices = Library.ByEmotion.Find(WantEmotion);
		if (!Choices || Choices->IsEmpty())
		{
			Choices = &Library.ByEmotion.CreateConstIterator().Value();
		}
	}
	SinceChange += Delta;
	const auto Pick = [&]()
	{
		Clip = (*Choices)[Random.RandRange(0, Choices->Num() - 1)];
		Time = 0.0f;
	};
	if (WantEmotion != Emotion || !Library.Clips.IsValidIndex(Clip))
	{
		Emotion = WantEmotion;
		Pick();
		// Start somewhere inside it: two people of the same mood never move together.
		Time = Random.FRand() * static_cast<float>(Library.Clips[Clip].Frames - 1) / Library.Fps * 0.7f;
		SinceChange = 0.0f;
	}
	if (bWantTalking != bTalking)
	{
		bTalking = bWantTalking;
		SinceChange = FMath::Min(SinceChange, 0.2f);
	}
	Time += Delta;
	const FPawnFaceMocapLibrary::FClip* Playing = &Library.Clips[Clip];
	if (Time * Library.Fps >= static_cast<float>(Playing->Frames - 1))
	{
		Pick();  // the next take of the same emotion; the easing below hides the cut
		SinceChange = FMath::Min(SinceChange, 0.15f);
		Playing = &Library.Clips[Clip];
	}
	const float At = FMath::Clamp(Time * Library.Fps, 0.0f, static_cast<float>(Playing->Frames - 1));
	const int32 Frame = FMath::Min(FMath::FloorToInt32(At), Playing->Frames - 2);
	const float Between = At - static_cast<float>(Frame);
	const uint8* A = Playing->Data.GetData() + Frame * FPawnFaceMocapLibrary::Channels;
	const uint8* B = A + FPawnFaceMocapLibrary::Channels;
	// Eased: quickly (80 ms, smoothing the capture's jitter) once settled, slowly (0.35 s) just after a change of
	// emotion or clip, so a face never jumps.
	const float Tau = SinceChange < 0.6f ? 0.35f : 0.08f;
	const float Ease = bStarted ? 1.0f - FMath::Exp(-Delta / Tau) : 1.0f;
	bStarted = true;
	for (int32 c = 0; c < FPawnFaceMocapLibrary::Channels; ++c)
	{
		const float Raw = FMath::Lerp(static_cast<float>(A[c]), static_cast<float>(B[c]), Between) / 255.0f;
		const float Want = Raw * (bTalking || Playing->bWhole ? 1.0f : Library.Quiet[c]);
		Curves[c] += (Want - Curves[c]) * Ease;
	}
	// A MetaHuman take's own controls beyond the curves, eased the same (back to none on any other clip).
	const int32 Controls = Library.RigControls.Num();
	if (Controls > 0)
	{
		Rig.SetNumZeroed(Controls);
		const bool bHas = Playing->Rig.Num() == Playing->Frames * Controls;
		const int8* RA = bHas ? Playing->Rig.GetData() + Frame * Controls : nullptr;
		for (int32 i = 0; i < Controls; ++i)
		{
			const float Want = RA ? FMath::Lerp(static_cast<float>(RA[i]), static_cast<float>(RA[i + Controls]), Between) / 127.0f : 0.0f;
			Rig[i] += (Want - Rig[i]) * Ease;
		}
	}
}

void FPawnFacePlayer::AddRig(TArray<float>& Out, float Amount) const
{
	if (!bStarted || Rig.Num() != Out.Num())
	{
		return;
	}
	for (int32 i = 0; i < Out.Num(); ++i)
	{
		Out[i] += Rig[i] * Amount;
	}
}

void FPawnFaceMocapLibrary::CurvesToMorphs(const float* In, bool bDirect, float Amount, TMap<FName, float>& Out) const
{
	if (!CanDrive())
	{
		return;
	}
	for (int32 c = 0; c < Channels; ++c)
	{
		const float Curve = In[c] * Amount;
		if (Curve <= 0.001f)
		{
			continue;
		}
		if (bDirect)
		{
			Out.FindOrAdd(Direct[c]) += Curve * Gain[c];
			continue;
		}
		for (const FDrive& Drive : Drives[c])
		{
			Out.FindOrAdd(Morphs[Drive.Morph]) += Curve * Drive.Weight;
		}
	}
}

void FPawnFaceMocapLibrary::AddNamedCurves(TArrayView<const FPawnArkitWeight> Named, float Amount, float* Out) const
{
	for (const FPawnArkitWeight& Entry : Named)
	{
		const int32 Channel = ChannelNames.IndexOfByKey(FString(Entry.Curve));
		if (Channel != INDEX_NONE)
		{
			Out[Channel] += Entry.Weight * Amount;
		}
	}
}

FVector4f FPawnFaceMocapLibrary::Wrinkles(const float* In) const
{
	if (!CanDrive())
	{
		return FVector4f(0.0f, 0.0f, 0.0f, 0.0f);
	}
	const auto C = [this, In](const TCHAR* Name)
	{
		const int32 Channel = ChannelNames.IndexOfByKey(FString(Name));
		return Channel == INDEX_NONE ? 0.0f : FMath::Clamp(In[Channel], 0.0f, 1.0f);
	};
	const auto Either = [&C](const TCHAR* Left, const TCHAR* Right) { return FMath::Max(C(Left), C(Right)); };
	// As the creator works them out from MakeHuman's units: the whole brow raised creases the forehead most, the inner
	// ends little (sad, afraid); the furrow from the brows drawn down; the smile lines from the corners, the cheeks and the
	// upper lip; the nose from a sneer.
	const float Forehead = 0.8f * FMath::Max(0.75f * Either(TEXT("browOuterUpLeft"), TEXT("browOuterUpRight")) + 0.25f * C(TEXT("browInnerUp")), 0.35f * C(TEXT("browInnerUp")));
	const float Furrow = Either(TEXT("browDownLeft"), TEXT("browDownRight"));
	const float Smile = FMath::Max3(Either(TEXT("mouthSmileLeft"), TEXT("mouthSmileRight")), 0.7f * Either(TEXT("cheekSquintLeft"), TEXT("cheekSquintRight")),
		0.6f * Either(TEXT("mouthUpperUpLeft"), TEXT("mouthUpperUpRight")));
	const float Nose = Either(TEXT("noseSneerLeft"), TEXT("noseSneerRight"));
	return FVector4f(Forehead, Furrow, Smile, Nose);
}

void FPawnFacePlayer::AddCurves(float* Out, float Amount) const
{
	const FPawnFaceMocapLibrary& Library = FPawnFaceMocapLibrary::Get();
	if (!Library.IsLoaded() || !bStarted)
	{
		return;
	}
	for (int32 c = 0; c < FPawnFaceMocapLibrary::Channels; ++c)
	{
		Out[c] += Curves[c] * Amount * Library.CaptureGain;
	}
}

void FPawnFacePreview::ShowUnits(const TArray<TPair<FName, float>>& NewUnits)
{
	if (NewUnits.IsEmpty())
	{
		Stop();
		return;
	}
	bool bSame = bOn && !bCaptured && NewUnits.Num() == Units.Num();
	for (int32 i = 0; bSame && i < Units.Num(); ++i)
	{
		bSame = Units[i].Key == NewUnits[i].Key && Units[i].Value == NewUnits[i].Value;
	}
	if (bSame)
	{
		return;
	}
	bOn = true;
	bCaptured = false;
	Units = NewUnits;
	Emotion = NAME_None;
	Time = 0.0f;
	Loops = 0;
}

void FPawnFacePreview::ShowCaptured(FName NewEmotion)
{
	if (bOn && bCaptured && Emotion == NewEmotion)
	{
		return;
	}
	bOn = true;
	bCaptured = true;
	Units.Reset();
	Emotion = NewEmotion;
	Take = 0;
	Time = 0.0f;
	Loops = 0;
}

void FPawnFacePreview::Stop()
{
	bOn = false;
	Units.Reset();
	Emotion = NAME_None;
	Time = 0.0f;
	Amount = 0.0f;
}

float FPawnFacePreview::HoldFor() const
{
	if (!bCaptured)
	{
		return HoldSeconds;
	}
	const FPawnFaceMocapLibrary& Library = FPawnFaceMocapLibrary::Get();
	const TArray<int32>* Takes = Library.ByEmotion.Find(Emotion);
	if (!Library.IsLoaded() || !Takes || Takes->IsEmpty())
	{
		return HoldSeconds;
	}
	const FPawnFaceMocapLibrary::FClip& Clip = Library.Clips[(*Takes)[Take % Takes->Num()]];
	return FMath::Clamp(static_cast<float>(Clip.Frames - 1) / Library.Fps - InSeconds, 0.5f, TakeSeconds);
}

void FPawnFacePreview::Tick(float Delta, TMap<FName, float>& Out, float* Curves, TArray<float>* Rig)
{
	if (!bOn)
	{
		return;
	}
	Time += FMath::Clamp(Delta, 0.0f, 0.1f);
	const float Hold = HoldFor();
	const float Cycle = InSeconds + Hold + OutSeconds + RestSeconds;
	if (Time >= Cycle)
	{
		Time -= Cycle;
		++Loops;
		++Take;  // a captured emotion's next take
	}
	// Eased in and out (smoothstep), so it grows from and settles back to a still face as a person's would.
	float T = 0.0f;
	if (Time < InSeconds)
	{
		T = Time / InSeconds;
	}
	else if (Time < InSeconds + Hold)
	{
		T = 1.0f;
	}
	else if (Time < InSeconds + Hold + OutSeconds)
	{
		T = 1.0f - (Time - InSeconds - Hold) / OutSeconds;
	}
	Amount = T * T * (3.0f - 2.0f * T);
	if (!bCaptured)
	{
		bool bShut = false;
		for (const TPair<FName, float>& Unit : Units)
		{
			Out.FindOrAdd(Unit.Key) += Unit.Value * Amount;
			bShut |= (Unit.Key == FName(TEXT("Face_EyeLeftClosure")) || Unit.Key == FName(TEXT("Face_AK_eyeBlinkLeft"))) && Unit.Value > 0.5f;
		}
		// A blink partway through the hold (not on an expression that shuts the eyes): the blink curves, which land on
		// whichever lids the body has.
		const float InHold = Time - InSeconds - Hold * 0.45f;
		const FPawnFaceMocapLibrary& Blinks = FPawnFaceMocapLibrary::Get();
		if (!bShut && InHold > 0.0f && InHold < 0.14f && Blinks.CanDrive())
		{
			for (const TCHAR* Lid : {TEXT("eyeBlinkLeft"), TEXT("eyeBlinkRight")})
			{
				const int32 Channel = Blinks.ChannelIndex(Lid);
				if (Channel != INDEX_NONE)
				{
					Curves[Channel] = 1.0f;
				}
			}
		}
		return;
	}
	// A captured take, from its start, faded in and out by the same curve (the actor was talking: the mouth moves too).
	const FPawnFaceMocapLibrary& Library = FPawnFaceMocapLibrary::Get();
	const TArray<int32>* Takes = Library.ByEmotion.Find(Emotion);
	if (!Library.IsLoaded() || !Takes || Takes->IsEmpty() || Amount <= 0.0f)
	{
		return;
	}
	const FPawnFaceMocapLibrary::FClip& Clip = Library.Clips[(*Takes)[Take % Takes->Num()]];
	if (Clip.Frames < 2)
	{
		return;
	}
	const float At = FMath::Clamp(FMath::Min(Time, InSeconds + Hold + OutSeconds) * Library.Fps, 0.0f, static_cast<float>(Clip.Frames - 1));
	const int32 Frame = FMath::Min(FMath::FloorToInt32(At), Clip.Frames - 2);
	const float Between = At - static_cast<float>(Frame);
	const uint8* A = Clip.Data.GetData() + Frame * FPawnFaceMocapLibrary::Channels;
	const uint8* B = A + FPawnFaceMocapLibrary::Channels;
	for (int32 c = 0; c < FPawnFaceMocapLibrary::Channels; ++c)
	{
		Curves[c] += FMath::Lerp(static_cast<float>(A[c]), static_cast<float>(B[c]), Between) / 255.0f * Amount * Library.CaptureGain;
	}
	const int32 Controls = Library.RigControls.Num();
	if (Rig && Rig->Num() == Controls && Controls > 0 && Clip.Rig.Num() == Clip.Frames * Controls)
	{
		const int8* RA = Clip.Rig.GetData() + Frame * Controls;
		for (int32 i = 0; i < Controls; ++i)
		{
			(*Rig)[i] += FMath::Lerp(static_cast<float>(RA[i]), static_cast<float>(RA[i + Controls]), Between) / 127.0f * Amount;
		}
	}
}
