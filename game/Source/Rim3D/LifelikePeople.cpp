#include "LifelikePeople.h"

#include "Engine/Engine.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"

#include "MakeHumanArt.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"

#include <memory>

namespace
{
	TAutoConsoleVariable<int32> GPawnLifelike(TEXT("Pawns.Lifelike"), 1,
		TEXT("1: faces of real people, living resting faces, real brow hairs, pores, no bare scalp (docs/design/photoreal-people.md); 0: people as they were. Live."), ECVF_Default);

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

UTexture* LifelikePeople::Brows(const FString& Base, uint32 Person)
{
	static TMap<FString, TWeakObjectPtr<UTexture>> Cache;
	static TSet<FString> Missing;
	const FString Name = LifelikeBrowName(Base, static_cast<int32>(Person % static_cast<uint32>(LifelikeBrowSheets)));
	if (const TWeakObjectPtr<UTexture>* Found = Cache.Find(Name); Found && Found->IsValid())
	{
		return Found->Get();
	}
	if (Missing.Contains(Name))
	{
		return nullptr;
	}
	UTexture* Texture = FPackageName::DoesPackageExist(FString(MakeHumanFolder) / Name)
		? LoadObject<UTexture>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, Name), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	if (Texture)
	{
		Cache.Add(Name, Texture);  // the brows wearing it keep it loaded
	}
	else
	{
		Missing.Add(Name);
		UE_LOG(LogTemp, Warning, TEXT("No %s (the art step skin-rules makes it): brows stay as they were"), *Name);
	}
	return Texture;
}

FName LifelikePeople::RealMorph(int32 Way)
{
	return FName(*FString::Printf(TEXT("Real%02d"), Way));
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
