#include "GameClock.h"

#include "Engine/Engine.h"
#include "Engine/GameEngine.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"

namespace
{
	bool GGameClockSteady = false;
	float GGameClockEngineMax = 0.0f;  // the engine's own MaxDeltaTime, put back at the end
	// What is added to the engine's clock in use (FApp::GetGameTime when steady, FPlatformTime otherwise). Nought until the
	// steady clock was used once, so play reads plain FPlatformTime.
	double GGameClockOffset = 0.0;
}

double GameClock::Seconds()
{
	return (GGameClockSteady ? FApp::GetGameTime() : FPlatformTime::Seconds()) + GGameClockOffset;
}

bool GameClock::StartSteady(double MaxStep)
{
	UGameEngine* Engine = Cast<UGameEngine>(GEngine);
	if (!Engine || MaxStep <= 0.0)
	{
		return false;
	}
	if (!GGameClockSteady)
	{
		const double Now = Seconds();
		GGameClockEngineMax = Engine->MaxDeltaTime;
		GGameClockSteady = true;
		GGameClockOffset = Now - FApp::GetGameTime();
	}
	Engine->MaxDeltaTime = static_cast<float>(MaxStep);
	return true;
}

void GameClock::StopSteady()
{
	if (!GGameClockSteady)
	{
		return;
	}
	const double Now = Seconds();
	GGameClockSteady = false;
	GGameClockOffset = Now - FPlatformTime::Seconds();
	if (UGameEngine* Engine = Cast<UGameEngine>(GEngine))
	{
		Engine->MaxDeltaTime = GGameClockEngineMax;
	}
}

bool GameClock::IsSteady()
{
	return GGameClockSteady;
}
