#include "LifelikePeople.h"

#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "TextureResource.h"

#include "RaceArt.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"

#include <memory>

namespace
{
	TAutoConsoleVariable<int32> GPawnLifelike(TEXT("Pawns.Lifelike"), 1,
		TEXT("1: faces of real people, living resting faces, real brow hairs, pores, no bare scalp (docs/design/photoreal-people.md); 0: people as they were. Live."), ECVF_Default);
	TAutoConsoleVariable<int32> GPawnLifelikeClose(TEXT("Pawns.LifelikeClose"), 1,
		TEXT("1: lifelike people have the deep eyes, lashes of single hairs, folded lids and sharp pores (docs/design/eyes.md). 0: as before them, to compare the two on the same face."), ECVF_Default);
	TAutoConsoleVariable<int32> GPawnSkinLively(TEXT("Pawns.SkinLively"), 0,
		TEXT("1: more shine, deeper pores, more blood and unevenness in the skin up close, shorter lashes (docs/design/skin-rules.md); 0: without. Needs Pawns.LifelikeClose."), ECVF_Default);

	/** The running game's defs; null while there is none. */
	std::shared_ptr<const colony::DefDatabase> LifelikeDefs()
	{
		if (GEngine)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				const USimSubsystem* Sim = Context.World() ? Context.World()->GetSubsystem<USimSubsystem>() : nullptr;
				if (Sim && Sim->GetDefs())
				{
					return Sim->GetDefs();
				}
			}
		}
		return nullptr;
	}

	struct FLifelikeRules
	{
		bool bRead = false;
		colony::RealFaceRules Faces;
		colony::LivingFaceRules Rest;
		colony::FaceLookRules Looks;
		colony::BrowRules Brows;
		colony::RaceFace Races[RaceCount];
	};

	const FLifelikeRules& LifelikeRules()
	{
		static FLifelikeRules Rules;
		if (!Rules.bRead)
		{
			if (const std::shared_ptr<const colony::DefDatabase> Defs = LifelikeDefs())
			{
				Rules.Faces = colony::RealFaceRules::read(*Defs);
				Rules.Rest = colony::LivingFaceRules::read(*Defs);
				Rules.Looks = colony::FaceLookRules::read(*Defs);
				Rules.Brows = colony::BrowRules::read(*Defs);
				for (int32 r = 0; r < RaceCount; ++r)
				{
					Rules.Races[r] = colony::raceFace(*Defs, TCHAR_TO_UTF8(RaceKinds[r].Name));
				}
				Rules.bRead = true;
			}
		}
		return Rules;
	}

	const TCHAR* const LifelikeSides[2] = {TEXT("Left"), TEXT("Right")};
}

bool IsLifelikeOn()
{
	return GPawnLifelike.GetValueOnGameThread() != 0;
}

bool IsLifelikeCloseOn()
{
	return IsLifelikeOn() && GPawnLifelikeClose.GetValueOnGameThread() != 0;
}

bool IsSkinLivelyOn()
{
	return IsLifelikeCloseOn() && GPawnSkinLively.GetValueOnGameThread() != 0;
}

void SetLifelikeCloseOn(bool bOn)
{
	GPawnLifelikeClose.AsVariable()->Set(bOn ? 1 : 0, ECVF_SetByCode);
}

void SetLifelikeOn(bool bOn)
{
	GPawnLifelike.AsVariable()->Set(bOn ? 1 : 0, ECVF_SetByCode);
}

const colony::RealFaceRules& LifelikePeople::Faces()
{
	return LifelikeRules().Faces;
}

const colony::LivingFaceRules& LifelikePeople::Rest()
{
	return LifelikeRules().Rest;
}

const colony::FaceLookRules& LifelikePeople::Looks()
{
	return LifelikeRules().Looks;
}

const colony::BrowRules& LifelikePeople::BrowShapes()
{
	return LifelikeRules().Brows;
}

float LifelikePeople::Slider(bool bFemale, const TCHAR* Key)
{
	const std::shared_ptr<const colony::DefDatabase> Defs = LifelikeDefs();
	return Defs ? colony::realFaceSlider(*Defs, bFemale, TCHAR_TO_UTF8(Key)) : 0.0f;
}

float LifelikePeople::Scalp(const char* HairStyle)
{
	const std::shared_ptr<const colony::DefDatabase> Defs = LifelikeDefs();
	return Defs ? colony::scalpUnderHair(*Defs, HairStyle) : 0.0f;
}

const colony::RaceFace& LifelikePeople::Race(int32 Race)
{
	return LifelikeRules().Races[Race > 0 && Race < RaceCount ? Race : 0];
}

float LifelikePeople::RaceSlider(int32 Race, bool bFemale, const TCHAR* Key)
{
	const std::shared_ptr<const colony::DefDatabase> Defs = LifelikeDefs();
	return Defs && Race > 0 && Race < RaceCount ? colony::raceFaceSlider(*Defs, TCHAR_TO_UTF8(RaceKinds[Race].Name), bFemale, TCHAR_TO_UTF8(Key)) : 0.0f;
}

UTexture2D* LifelikePeople::Brows(bool bFemale, const colony::BrowStyle& Style, uint32 Person)
{
	const colony::BrowRules& Rules = BrowShapes();
	if (Rules.shapes.empty())
	{
		return nullptr;
	}
	// Four different sets of hairs are enough for nobody to see twins, and let people with the same brows share a picture.
	const colony::BrowStyle Worn = colony::tidyBrows(Rules, Style);
	const uint32 Hairs = Person % 4u;
	const uint64 Key = (bFemale ? 1ull : 0ull) | (static_cast<uint64>(Hairs) << 1) | (static_cast<uint64>(Worn.shape) << 8)
		| (static_cast<uint64>(FMath::RoundToInt32(Worn.thickness * 20.0f)) << 16) | (static_cast<uint64>(FMath::RoundToInt32(Worn.fullness * 10.0f)) << 24)
		| (static_cast<uint64>(FMath::RoundToInt32(Worn.arch * 10.0f) + 10) << 32);
	static TMap<uint64, TWeakObjectPtr<UTexture2D>> Cache;  // the brows wearing them keep them loaded
	if (const TWeakObjectPtr<UTexture2D>* Found = Cache.Find(Key); Found && Found->IsValid())
	{
		return Found->Get();
	}
	constexpr int32 Size = 1024;
	const std::vector<uint8_t> Card = colony::drawBrows(Rules, bFemale, Worn, Hairs, Size);
	UTexture2D* Texture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
	if (!Texture)
	{
		return nullptr;
	}
	TArray<FColor> Level;
	Level.SetNumUninitialized(Size * Size);
	for (int32 i = 0; i < Level.Num(); ++i)
	{
		const uint8 Light = Card[static_cast<size_t>(i) * 2];
		Level[i] = FColor(Light, Light, Light, Card[static_cast<size_t>(i) * 2 + 1]);
	}
	FTexturePlatformData* Platform = Texture->GetPlatformData();
	for (int32 Side = Size, Index = 0; Side >= 4; Side /= 2, ++Index)
	{
		const int64 Bytes = static_cast<int64>(Side) * Side * static_cast<int64>(sizeof(FColor));
		FTexture2DMipMap* Mip = nullptr;
		if (Index == 0)
		{
			Mip = &Platform->Mips[0];
			FMemory::Memcpy(Mip->BulkData.Lock(LOCK_READ_WRITE), Level.GetData(), Bytes);
		}
		else
		{
			Mip = new FTexture2DMipMap(Side, Side, 1);
			Platform->Mips.Add(Mip);
			Mip->BulkData.Lock(LOCK_READ_WRITE);
			FMemory::Memcpy(Mip->BulkData.Realloc(Bytes), Level.GetData(), Bytes);
		}
		Mip->BulkData.Unlock();
		// The next one down: the middle of every four.
		const int32 Half = Side / 2;
		TArray<FColor> Next;
		Next.SetNumUninitialized(Half * Half);
		for (int32 y = 0; y < Half; ++y)
		{
			for (int32 x = 0; x < Half; ++x)
			{
				const FColor& A = Level[2 * y * Side + 2 * x];
				const FColor& B = Level[2 * y * Side + 2 * x + 1];
				const FColor& C = Level[(2 * y + 1) * Side + 2 * x];
				const FColor& D = Level[(2 * y + 1) * Side + 2 * x + 1];
				const uint8 Light = static_cast<uint8>((A.R + B.R + C.R + D.R + 2) / 4);
				Next[y * Half + x] = FColor(Light, Light, Light, static_cast<uint8>((A.A + B.A + C.A + D.A + 2) / 4));
			}
		}
		Level = MoveTemp(Next);
	}
	Texture->SRGB = true;
	Texture->NeverStream = true;
	Texture->LODGroup = TEXTUREGROUP_Character;
	Texture->UpdateResource();
	Cache.Add(Key, Texture);
	return Texture;
}

FName LifelikePeople::RealMorph(int32 Way)
{
	return FName(*FString::Printf(TEXT("Real%02d"), Way));
}

FName LifelikePeople::UnevenMorph(int32 Way)
{
	return FName(*FString::Printf(TEXT("Uneven%s"), UTF8_TO_TCHAR(colony::kUnevenNames[FMath::Clamp(Way, 0, colony::kUnevenWays - 1)])));
}

void LifelikePeople::Uneven(const FPawnFaceMocapLibrary& Library, const colony::LivingFace& Face, FCurves& Curves)
{
	for (int32 c = 0; c < FMath::Min(Library.ChannelNames.Num(), FPawnFaceMocapLibrary::Channels); ++c)
	{
		const FString& Name = Library.ChannelNames[c];
		const int32 Side = Name.EndsWith(LifelikeSides[0]) ? 0 : (Name.EndsWith(LifelikeSides[1]) ? 1 : -1);
		// Blinks shut both eyes alike, and looking is no expression.
		if (Side < 0 || Name.StartsWith(TEXT("eyeBlink")) || Name.StartsWith(TEXT("eyeLook")) || Name == TEXT("mouthLeft") || Name == TEXT("mouthRight") || Name.StartsWith(TEXT("jaw")))
		{
			continue;
		}
		Curves[c] *= Name.StartsWith(TEXT("brow")) ? Face.brows[Side] : (Name.StartsWith(TEXT("eye")) ? Face.eyes[Side] : Face.mouth[Side]);
	}
}

void LifelikePeople::AddRest(const FPawnFaceMocapLibrary& Library, const colony::LivingFace& Face, float Amount, FCurves& Curves)
{
	// The rules say how far the shape itself goes; a curve's own gain is taken out.
	const auto Add = [&Library, &Curves, Amount](const FString& Name, float Value)
	{
		const int32 Index = Library.ChannelIndex(*Name);
		if (Index != INDEX_NONE)
		{
			// Never past what a face at rest has: a smile that is on already isn't made wider.
			const float Own = Value * Amount / FMath::Max(Library.Gain[Index], 0.1f);
			Curves[Index] += Own * (1.0f - FMath::Clamp(Curves[Index], 0.0f, 1.0f));
		}
	};
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const TCHAR* const End = LifelikeSides[Side];
		Add(FString(TEXT("eyeBlink")) + End, Face.blink[Side]);
		Add(FString(TEXT("eyeSquint")) + End, Face.squint[Side]);
		Add(FString(TEXT("browOuterUp")) + End, Face.browOuterUp[Side]);
		Add(FString(TEXT("mouthSmile")) + End, Face.smile[Side]);
		Add(FString(TEXT("mouthFrown")) + End, Face.frown[Side]);
		Add(FString(TEXT("mouth")) + End, Face.mouthSide[Side]);
	}
	Add(TEXT("browInnerUp"), Face.browInnerUp);
	Add(TEXT("jawOpen"), Face.jawOpen);
}
