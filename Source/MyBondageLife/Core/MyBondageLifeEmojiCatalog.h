// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UAnimMontage;
class UAnimSequence;

/** One row of DT_Emoji (ST_Emoji). */
struct FMyBondageLifeEmojiItem
{
	FName RowId;
	TSoftObjectPtr<UAnimSequence> BodyAnmi;
	TSoftObjectPtr<UAnimMontage> FaceAnmi;
};

/** Emoji catalogue: maps a body animation to the facial montage played with it. */
class FMyBondageLifeEmojiCatalog
{
public:
	static void Refresh();
	static void EnsureLoaded();

	static const TArray<FMyBondageLifeEmojiItem>& GetItems();
	static const FMyBondageLifeEmojiItem* FindByBodySequence(const UAnimSequence* Sequence);
	static UAnimMontage* GetFaceMontageForBodySequence(const UAnimSequence* Sequence);

private:
	static TArray<FMyBondageLifeEmojiItem> Items;
};
