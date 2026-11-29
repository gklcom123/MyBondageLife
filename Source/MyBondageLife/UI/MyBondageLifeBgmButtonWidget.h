// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MyBondageLifeBgmButtonWidget.generated.h"

class UButton;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeBgmButtonChosen, int32, BgmId);

/** 一首 BGM 的条目控件：W_Name 显示名字，W_Confirm 切换。 */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeBgmButtonWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UFUNCTION(BlueprintCallable, Category = "BGM")
	void Setup(int32 InBgmId, const FString& InName, bool bPlaying);

	UPROPERTY(BlueprintAssignable, Category = "BGM")
	FMyBondageLifeBgmButtonChosen OnChosen;

protected:
	void BuildLayout();

	UFUNCTION() void HandleConfirmClicked();

	int32 BgmId = 1;
	FString BgmName;
	bool bIsCurrent = false;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(Transient) TObjectPtr<UButton> ConfirmButton;
	bool bBuilt = false;
};
