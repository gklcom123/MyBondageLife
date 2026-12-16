// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyBondageLife.h"
#include "Core/MyBondageLifeAudioSubsystem.h"
#include "Modules/ModuleManager.h"
#include "Sound/AudioSettings.h"

class FMyBondageLifeModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		// Audio devices copy this floor at startup. The engine defaults to 0.4.
		UAudioSettings* AudioSettings = GetMutableDefault<UAudioSettings>();
		AudioSettings->GlobalMinPitchScale = FMath::Min(
			AudioSettings->GlobalMinPitchScale, UMyBondageLifeAudioSubsystem::EarOcclusionPitch);
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FMyBondageLifeModule, MyBondageLife, "MyBondageLife");

DEFINE_LOG_CATEGORY(LogMyBondageLife)