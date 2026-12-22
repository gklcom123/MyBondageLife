// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MyBondageLifeHandItemWidgets.generated.h"

class UButton;
class UPanelWidget;
class UTextBlock;
class UTexture2D;
class UUniformGridPanel;
class UMyBondageLifeHandItemWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeHandItemPicked, FName, ItemId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeHandItemRemoveRequested);

/** One cell in WBP_HandItemPicker (WBP_HandItem). */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeHandItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeConstruct() override;

	void SetupItem(FName InItemId, const FString& DisplayName, UTexture2D* Icon = nullptr);
	FName GetItemId() const { return ItemId; }

	UPROPERTY(BlueprintAssignable, Category = "HandItem")
	FMyBondageLifeHandItemPicked OnPicked;

protected:
	UFUNCTION()
	void HandleButtonClicked();

	void ApplyIcon(UTexture2D* Icon);

	UPROPERTY(Transient)
	TObjectPtr<UButton> Button;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> NameText;

	FName ItemId;
};

/** Hand-item picker popup (WBP_HandItemPicker). */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeHandItemPickerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	void OpenPicker(const FString& InCurrentItemId);
	void ClosePicker();

	UPROPERTY(BlueprintAssignable, Category = "HandItem")
	FMyBondageLifeHandItemPicked OnItemChosen;

	UPROPERTY(BlueprintAssignable, Category = "HandItem")
	FMyBondageLifeHandItemRemoveRequested OnRemoveChosen;

protected:
	void BuildLayout();
	void RefreshContents();

	UFUNCTION() void HandleItemPicked(FName ItemId);
	UFUNCTION() void HandleRemoveClicked();
	UFUNCTION() void HandleCancelClicked();

	UPROPERTY(Transient) TObjectPtr<class UWidget> PickerPanel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PickerTitle;
	UPROPERTY(Transient) TObjectPtr<UUniformGridPanel> PickerUGrid;
	UPROPERTY(Transient) TObjectPtr<UButton> RemoveButton;
	UPROPERTY(Transient) TObjectPtr<UButton> CancelButton;
	UPROPERTY(Transient) TArray<TObjectPtr<UMyBondageLifeHandItemWidget>> ItemWidgets;

	FString CurrentItemId;
	FString ChosenItemId;
	bool bLayoutBuilt = false;
};
