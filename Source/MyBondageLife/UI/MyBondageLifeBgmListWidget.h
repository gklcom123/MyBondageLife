// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MyBondageLifeBgmListWidget.generated.h"

class UButton;
class UVerticalBox;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeBgmChosen, int32, BgmId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeBgmPanelClosed);

UCLASS()
class UMyBondageLifeBgmRowProxy : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY() TObjectPtr<class UMyBondageLifeBgmListWidget> Owner;
	int32 BgmId = 1;

	UFUNCTION() void HandleClicked();
};

/** 房间 BGM 选择面板：接管 WBP 的 W_ListBox / W_Close。 */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeBgmListWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UMyBondageLifeBgmListWidget(const FObjectInitializer& ObjectInitializer);

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UFUNCTION(BlueprintCallable, Category = "BGM")
	void OpenForBgm(int32 CurrentBgmId);

	UFUNCTION(BlueprintCallable, Category = "BGM")
	void ClosePanel();

	UPROPERTY(BlueprintAssignable, Category = "BGM")
	FMyBondageLifeBgmChosen OnBgmChosen;

	UPROPERTY(BlueprintAssignable, Category = "BGM")
	FMyBondageLifeBgmPanelClosed OnPanelClosed;

protected:
	void BuildLayout();
	void RebuildList();

	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleButtonChosen(int32 InBgmId);

	int32 CurrentId = 1;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> ListBox;
	UPROPERTY(Transient) TObjectPtr<UButton> CloseButton;
	bool bBuilt = false;
	/** WBP_BGM_Button 的类：硬引用，保证打包后 cooker 保留并且不依赖运行时 AssetRegistry。 */
	UPROPERTY() TSubclassOf<class UMyBondageLifeBgmButtonWidget> RowButtonClass;
	UPROPERTY(Transient) TArray<TObjectPtr<class UMyBondageLifeBgmButtonWidget>> RowButtons;
};
