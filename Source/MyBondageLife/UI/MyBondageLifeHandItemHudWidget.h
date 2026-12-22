// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MyBondageLifeHandItemHudWidget.generated.h"

class UTextBlock;

/** Text prompt shown while aiming a hand item at another player. */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeHandItemHudWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	void SetPrompt(const FString& Text);
	void HidePrompt();

protected:
	void BuildLayout();

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PromptText;

	bool bLayoutBuilt = false;
};

/** Local-only screen-space X marker rendered over the selected target. */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeHandItemTargetMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

protected:
	void BuildLayout();

	bool bLayoutBuilt = false;
};
