#pragma once

#include "CoreMinimal.h"

struct FMyBondageLifeGiftItem
{
	bool bRestraint = false;
	FString Id;

	bool operator==(const FMyBondageLifeGiftItem& Other) const
	{
		return bRestraint == Other.bRestraint && Id == Other.Id;
	}
};

struct FMyBondageLifeGiftOption
{
	FString Id;
	FString Label;
	TArray<FMyBondageLifeGiftItem> Items;
};

struct FMyBondageLifeGiftPreview
{
	TArray<FMyBondageLifeGiftOption> Options;
	bool bOptionRequired = false;
	int64 TierBonusCoins = 0;
	int64 ConversionCoins = 0;
};

struct FMyBondageLifeGiftReceipt
{
	int64 CoinsAwarded = 0;
	TArray<FMyBondageLifeGiftItem> Items;
	TArray<FMyBondageLifeGiftItem> AlreadyOwned;
};
