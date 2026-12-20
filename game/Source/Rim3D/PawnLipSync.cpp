#include "PawnLipSync.h"

#include "PawnFaceMocap.h"
#include "SoundSubsystem.h"

namespace
{
	struct FLipSyncCached
	{
		TWeakPtr<const FSoundClip> Clip;
		TSharedPtr<const colony::LipTrack> Track;
	};
	// By clip, on the game thread. Clips live as long as their cue (the whole game), so this stays small: one track per
	// voice clip heard, a few kB each.
	TMap<const FSoundClip*, FLipSyncCached> GLipSyncTracks;
	int32 GLipSyncRead = 0;

	/** The library's channel for an ARKit curve name; INDEX_NONE when it has none. */
	int32 LipSyncChannel(const FPawnFaceMocapLibrary& Library, const FString& Name)
	{
		return Library.ChannelNames.IndexOfByKey(Name);
	}
}

TSharedPtr<const colony::LipTrack> FPawnLipSync::TrackFor(const TSharedPtr<const FSoundClip>& Clip)
{
	if (!Clip.IsValid())
	{
		return nullptr;
	}
	if (FLipSyncCached* Found = GLipSyncTracks.Find(Clip.Get()))
	{
		if (Found->Clip.Pin() == Clip)
		{
			return Found->Track;
		}
	}
	TSharedPtr<colony::LipTrack> Track = MakeShared<colony::LipTrack>(colony::readLipSync(Clip->Samples.GetData(),
		static_cast<std::size_t>(Clip->Samples.Num()), Clip->Channels, Clip->SampleRate));
	Track->seen.clear();  // only kept for tests and tuning
	Track->seen.shrink_to_fit();
	++GLipSyncRead;
	GLipSyncTracks.Add(Clip.Get(), FLipSyncCached{Clip, Track});
	return Track;
}

float FPawnLipSync::Apply(const FPawnFaceMocapLibrary& Library, const colony::LipTrack& Track, float Seconds, float Amount, float* Curves)
{
	const float Share = FMath::Clamp(Track.activity(Seconds) * Amount, 0.0f, 1.0f);
	if (Share <= 0.0f || !Library.CanDrive())
	{
		return 0.0f;
	}
	float Lip[colony::kLipCurves];
	Track.at(Seconds, Lip);
	for (int32 C = 0; C < colony::kLipCurves; ++C)
	{
		const colony::LipCurve Curve = static_cast<colony::LipCurve>(C);
		const FString Base = UTF8_TO_TCHAR(colony::lipCurveName(Curve));
		const bool bKeepLarger = Curve == colony::LipCurve::MouthSmile || Curve == colony::LipCurve::MouthStretch;
		const auto Lay = [&](const FString& Name)
		{
			const int32 Channel = LipSyncChannel(Library, Name);
			if (Channel == INDEX_NONE)
			{
				return;
			}
			const float Own = Curves[Channel];
			const float Target = bKeepLarger ? FMath::Max(Own, Lip[C]) : Lip[C];
			Curves[Channel] = Own + (Target - Own) * Share;
		};
		if (colony::lipCurveSided(Curve))
		{
			Lay(Base + TEXT("Left"));
			Lay(Base + TEXT("Right"));
		}
		else
		{
			Lay(Base);
		}
	}
	return Share;
}

int32 FPawnLipSync::TracksRead()
{
	return GLipSyncRead;
}
