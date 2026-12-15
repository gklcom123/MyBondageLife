// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TimerManager.h"
#include "MyBondageLifeBodyPresetMenu.generated.h"

class UEditableTextBox;
class UMyBondageLifeAccountSubsystem;
class UMyBondageLifeBodyPresetMenu;
class UUserWidget;
class APlayerController;
enum class EMyBondageLifeBodyPresetAction : uint8;

UCLASS()
class UMyBondageLifeBodyPresetRowClick : public UObject
{
	GENERATED_BODY()

public:
	TWeakObjectPtr<UMyBondageLifeBodyPresetMenu> Menu;
	int32 Slot = INDEX_NONE;
	EMyBondageLifeBodyPresetAction Action;

	UFUNCTION()
	void Click();
};

/** Binds the existing widget assets without changing their designer layout. */
UCLASS()
class UMyBondageLifeBodyPresetMenu : public UObject
{
	GENERATED_BODY()

public:
	bool Open(APlayerController* Player, TFunction<void()> OnClose, TFunction<bool()> AreHandsRestrained = {});
	bool CloseTopPopup();
	void Close();
	void OpenAction(int32 Slot, EMyBondageLifeBodyPresetAction Action);

private:
	void RefreshRows(const FText& ListError = FText::GetEmpty());
	void LoadSlots();
	void RefreshHandsRestriction();
	void CloseDialog();

	UFUNCTION() void ConfirmAction();
	UFUNCTION() void CancelAction();
	UFUNCTION() void CloseMenu();

	UPROPERTY(Transient) TObjectPtr<UUserWidget> MenuWidget;
	UPROPERTY(Transient) TObjectPtr<UUserWidget> Dialog;
	UPROPERTY(Transient) TObjectPtr<UEditableTextBox> NameInput;
	UPROPERTY(Transient) TArray<TObjectPtr<UMyBondageLifeBodyPresetRowClick>> RowClicks;
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> Account;

	TFunction<void()> OnClosed;
	TFunction<bool()> AreHandsRestrained;
	FTimerHandle HandsRestrictionTimer;
	FText SlotListError;
	bool bHandsRestrained = false;
	TArray<FString> Names;
	int32 ActiveSlot = INDEX_NONE;
	EMyBondageLifeBodyPresetAction ActiveAction;
	FText ConfirmationText;
	bool bRequestPending = false;
};
