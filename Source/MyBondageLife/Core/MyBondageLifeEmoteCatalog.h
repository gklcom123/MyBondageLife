// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UAnimMontage;
class UTexture2D;
class USoundCue;

/** One row of DT_Emote (ST_Emote). */
struct FMyBondageLifeEmoteItem
{
	FName EmoteId;
	FString Name;
	TSoftObjectPtr<UAnimMontage> Montage;
	TArray<int32> StateConditions;  // Enum_CharcState 多选：0=Idle 1=Sit 2=GroundSit 3=Pet
	bool bArmBound = false;
	bool bLegBound = false;
	/** 播放该表情时忽略衣物高跟鞋的 FeetOffset。 */
	bool bIgnoreHeel = false;

	/** 播放表情时循环播放的音效（SoundCue）。 */
	TSoftObjectPtr<USoundCue> PlaySound;
	TSoftObjectPtr<UTexture2D> Icon;
};

/**
 *  Emote catalogue: reads /Game/DataTable/DT_Emote once.
 *  StateCondition bits: 1=Standing, 2=Sitting(chair), 4=Sitting(ground), 8=PetMode.
 */
class FMyBondageLifeEmoteCatalog
{
public:
	static void Refresh();
	static void EnsureLoaded();

	static const TArray<FMyBondageLifeEmoteItem>& GetItems();
	static const FMyBondageLifeEmoteItem* Find(FName EmoteId);

	/** True when the item's StateCondition allows the given state bit. */
	static bool MatchesState(const FMyBondageLifeEmoteItem& Item, int32 StateValue);

private:
	static TArray<FMyBondageLifeEmoteItem> Items;
};
