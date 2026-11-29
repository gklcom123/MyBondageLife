// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class USoundCue;

struct FMyBondageLifeBgmItem
{
	int32 Id = 1;
	TSoftObjectPtr<USoundCue> Bgm;
	FString Name;
	FName RowName;
};

class MYBONDAGELIFE_API FMyBondageLifeBgmCatalog
{
public:
	static void Refresh();
	static const TArray<FMyBondageLifeBgmItem>& GetItems();
	static int32 GetItemCount();
	static const FMyBondageLifeBgmItem* Find(int32 BgmId);
	static int32 ClampId(int32 BgmId);
	static int32 StepId(int32 BgmId, int32 Delta);
	static USoundCue* LoadCue(int32 BgmId);
	static FString GetDisplayName(int32 BgmId);

private:
	static void EnsureLoaded();
	static TArray<FMyBondageLifeBgmItem> Items;
	static bool bLoaded;
};
