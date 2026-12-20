// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Misc/ConfigCacheIni.h"

namespace MyBondageLifeLocalSettings
{
	inline constexpr TCHAR Section[] = TEXT("/Script/MyBondageLife.Settings");
	inline constexpr TCHAR EarMuffling[] = TEXT("bEnableEarMuffling");
	inline constexpr TCHAR StruggleMinigame[] = TEXT("bEnableStruggleMinigame");

	inline bool GetToggle(const TCHAR* Key)
	{
		bool bEnabled = true;
		if (GConfig)
		{
			GConfig->GetBool(Section, Key, bEnabled, GGameUserSettingsIni);
		}
		return bEnabled;
	}

	inline void SetToggle(const TCHAR* Key, bool bEnabled)
	{
		if (GConfig)
		{
			GConfig->SetBool(Section, Key, bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}
}
