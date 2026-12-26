#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "SuitArtCommandlet.generated.h"

/**
 * Imports the worn suits (docs/design/suit-body.md, `visual.suit.meshes`) from assets/raw/suits/<Name>/ (made by
 * tools/imperial/install_pack.py from the finished models) onto the creator's skeleton, as SK_Suit_<Name> with three levels
 * of detail and an instance of M_SuitPlate each, into /Game/Rim3D/Generated/Suits (not in Git; run it again to make them,
 * after MakeHumanArt):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=SuitArt -unattended -nosplash -nullrhi
 */
UCLASS()
class USuitArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	USuitArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
