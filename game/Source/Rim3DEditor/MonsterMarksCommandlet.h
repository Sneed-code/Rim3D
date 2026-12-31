#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "MonsterMarksCommandlet.generated.h"

/**
 * Makes what the marks on monsters are drawn with (docs/design/monster-making.md "No two alike") out of the sheets tools/monsters/marks.py
 * painted, into /Game/Rim3D/Generated/Marks (not in Git; run this again to make it):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=MonsterMarks -In=assets/raw/marks -unattended -nosplash
 *
 * - T_<model>_Marks: four kinds of marks on one sheet, one a channel, plain numbers;
 * - M_BodyMarks: laid over a whole body (ASimAnimalActor::SetVary): each kind in its own colour, sunk in or lying on top.
 */
UCLASS()
class UMonsterMarksCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UMonsterMarksCommandlet();
	virtual int32 Main(const FString& Params) override;
};
