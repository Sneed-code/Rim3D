#pragma once

#include "CoreMinimal.h"

#include "ColonySim/Entity.h"
#include "ColonySim/JobTitles.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

/**
 * The job title beside a name: "farmer", "builder", "miner" (sneed 2026-12-24, docs/design/job-titles.md). The sim says what it
 * is (colony::JobTitles); every list and box that names one of the colony's people takes it from here.
 */
namespace JobTitleText
{
	/** "farmer", or "slave farmer" for a slave; empty for anybody who has no title. */
	inline FString Of(const colony::Sim& Sim, colony::Entity Pawn)
	{
		const std::string Title = Sim.jobTitles().titleOf(Pawn);
		const entt::registry& Reg = Sim.things().registry();
		const bool bSlave = Reg.valid(Pawn) && Reg.all_of<colony::Slave>(Pawn);
		if (Title.empty())
		{
			return bSlave ? FString(TEXT("slave")) : FString();
		}
		return (bSlave ? TEXT("slave ") : TEXT("")) + FString(UTF8_TO_TCHAR(Title.c_str()));
	}

	/** ", farmer" to put straight after a name; empty without a title. */
	inline FString After(const colony::Sim& Sim, colony::Entity Pawn)
	{
		const FString Title = Of(Sim, Pawn);
		return Title.IsEmpty() ? FString() : TEXT(", ") + Title;
	}

	/** What a title means, for tooltips. */
	inline const TCHAR* Tip()
	{
		return TEXT("Their job title comes from the work they have done most these last days, and from their work priorities while they have done little");
	}
}
