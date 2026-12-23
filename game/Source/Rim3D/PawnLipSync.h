// Lip sync for pawn voices (docs/design/faces-mocap.md "Lip sync").

#pragma once

#include "CoreMinimal.h"
#include "ColonySim/LipSync.h"

struct FSoundClip;
class FPawnFaceMocapLibrary;

/**
 * Any voice clip a pawn plays moves its mouth: each clip is read once by colony::readLipSync (loudness, voicing,
 * formants, hiss, closures; about 8 ms per second of sound) and kept, and while it plays the pawn's live face lays
 * the track's ARKit mouth curves over its own mouth. Every face mode takes ARKit curves, so it works with our own
 * shapes, MetaHuman's face shapes and MetaHuman's full rig.
 */
class FPawnLipSync
{
public:
	/** The track for a clip, read the first time it is asked for. Null for no clip. */
	static TSharedPtr<const colony::LipTrack> TrackFor(const TSharedPtr<const FSoundClip>& Clip);
	/**
	 * Lays the track's mouth at `Seconds` into the clip onto `Curves` (the library's Channels ARKit curves): the mouth
	 * curves the track moves are replaced by the track's (smiles and stretches keep the larger, so a happy face keeps
	 * smiling as it talks), as far as the track is speaking then, times `Amount`. Returns how far (0 to 1).
	 */
	static float Apply(const FPawnFaceMocapLibrary& Library, const colony::LipTrack& Track, float Seconds, float Amount, float* Curves);
	/** Clips read so far (the smoke test). */
	static int32 TracksRead();
};
