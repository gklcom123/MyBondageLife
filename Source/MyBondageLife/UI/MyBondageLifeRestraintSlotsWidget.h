// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "MyBondageLifeRestraintSlotsWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UMyBondageLifeRestraintSlotsWidget;

/** Per-slot click forwarding (dynamic delegates need a UObject). */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeRestraintSlotClickProxy : public UObject
{
	GENERATED_BODY()

public:

	UFUNCTION()
	void HandleClicked();

	UPROPERTY(Transient)
	TObjectPtr<UMyBondageLifeRestraintSlotsWidget> Owner;

	int32 Slot = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeRestraintSlotClicked, int32, SlotIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMyBondageLifeRestraintColorRequested, int32, Slot, int32, Channel);

/**
 *  The 12 restraint slots plus the hint line under them.
 *
 *  Split out of the wardrobe panel so it can be designed on its own in
 *  /Game/UI/WBP_RestraintSlots (parent = this class).
 */
/** Click relay for one restraint colour button. */
UCLASS()
class UMyBondageLifeRestraintColorProxy : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY() TObjectPtr<class UMyBondageLifeRestraintSlotsWidget> Owner;
	int32 Slot = 0;
	int32 Channel = 1;

	UFUNCTION() void HandleClicked();
};

UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeRestraintSlotsWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;

	/** Empty = the local player; otherwise another account's wardrobe. */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void SetViewAccount(const FString& InAccount);

	/** 奴隶控制面板：仅主人查看奴隶时显示。 */
	void RefreshSlaveControlPanel();

	UFUNCTION()
	void HandleTractionClicked();

	UFUNCTION()
	void HandleTractionStateChanged();

	UFUNCTION()
	void HandleKneeDownClicked();

	UFUNCTION()
	void HandleOrgasmClicked();

	void HandleControlStateChanged();
	bool bControlBound = false;

	bool bTractionBound = false;

	/** Re-reads the equipment and repaints every slot. */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void RefreshSlots();

	UFUNCTION(BlueprintImplementableEvent, Category = "Restraint")
	void OnLayoutBuilt();

	UPROPERTY(BlueprintAssignable, Category = "Restraint")
	FMyBondageLifeRestraintSlotClicked OnSlotClicked;

	UPROPERTY(BlueprintAssignable, Category = "Restraint")
	FMyBondageLifeRestraintColorRequested OnColorRequested;

	void HandleColorClicked(int32 Slot, int32 Channel);

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<class UButton>> ColorButtons;

	UPROPERTY(Transient)
	TArray<TObjectPtr<class UMyBondageLifeRestraintColorProxy>> ColorProxies;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint", meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UButton>> SlotButtons;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint", meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UImage>> SlotIcons;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint", meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UTextBlock>> SlotLabels;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint", meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UTextBlock>> SlotGearLabels;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint", meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UImage>> SlotLockBadges;

	/** W_XF_Label / W_Ele_Label: summary of the restraint slots currently shown. */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> LibidoSummaryLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ElecSummaryLabel;

protected:

	void BuildLayout();
	void HandleSlotClicked(int32 SlotIndex);

	UFUNCTION()
	void HandleRestraintsChanged();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMyBondageLifeRestraintSlotClickProxy>> ClickProxies;

	UPROPERTY(Transient)
	TMap<int32, FSlateBrush> DesignedEmptyIconBrushes;

	FString ViewAccount;
	bool bLayoutBuilt = false;
};
