// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UAnimMontage;
class USkeletalMesh;
class UTexture2D;

/** One row of DT_HandItem (ST_HandItem). */
struct FMyBondageLifeHandItem
{
	FName ItemId;
	FString Name;
	TSoftObjectPtr<USkeletalMesh> ItemMesh;
	bool bHasLMBAction = false;
	bool bHasRMBAction = false;
	FString LMBTipText;
	FString RMBTipText;
	FString LMBTipChat;
	FString RMBTipChat;
	TSoftObjectPtr<UAnimMontage> LMBAnimation;
	TSoftObjectPtr<UAnimMontage> RMBAnimation;
	TSoftObjectPtr<UAnimMontage> HandAnimation;
	float InteractionDistance = 0.0f;
	TSoftObjectPtr<UTexture2D> Icon;

	bool HasAnyAction() const { return bHasLMBAction || bHasRMBAction; }
};

/** Hand-item catalogue: reads /Game/DataTable/DT_HandItem once and answers queries. */
class FMyBondageLifeHandItemCatalog
{
public:
	static void Refresh();
	static void EnsureLoaded();

	static const TArray<FMyBondageLifeHandItem>& GetItems();
	static const FMyBondageLifeHandItem* Find(FName ItemId);

private:
	static TArray<FMyBondageLifeHandItem> Items;
	static bool bLoaded;
};
