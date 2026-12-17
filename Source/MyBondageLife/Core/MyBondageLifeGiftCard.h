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
	bool bWillConvert = false;
	int64 ConversionCoins = 0;
};

struct FMyBondageLifeGiftReceipt
{
	bool bConverted = false;
	int64 CoinsAwarded = 0;
	TArray<FMyBondageLifeGiftItem> Items;
	TArray<FMyBondageLifeGiftItem> AlreadyOwned;
};
