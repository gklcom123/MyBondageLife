// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MyBondageLifeWardrobeWidget.generated.h"

class UBorder;
class UButton;
class UCanvasPanel;
class UImage;
class UOverlay;
class UEditableTextBox;
class UTextBlock;
class UTexture2D;
class UTextureRenderTarget2D;
class AMyBondageLifeCharacter;
class ASceneCapture2D;
class APointLight;
class AStaticMeshActor;

class UMyBondageLifeWardrobeWidget;
class UMyBondageLifeBodyPresetMenu;
struct FMyBondageLifeRestraintLock;

/** Carries the slot / item of a button click into a per-instance handler. */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeWardrobeClickProxy : public UObject
{
	GENERATED_BODY()

public:

	UFUNCTION()
	void HandleClicked();

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMyBondageLifeWardrobeWidget> Owner;

	/** True for a picker item button, false for a slot button. */
	bool bIsItemButton = false;

	/** True for the picker "取消" button. */
	bool bClosePicker = false;

	/** True for a lock choice in the lock menu. */
	bool bLockChoice = false;

	/** True for the "上锁 / 开锁" action button. */
	bool bLockAction = false;

	/** True for the confirm / cancel buttons of the lock parameter popup. */
	bool bLockConfirm = false;
	bool bLockCancel = false;

	/** Lock type carried by a lock menu button (1..5). */
	int32 LockType = 0;

	int32 Slot = 0;
	FName ItemId;
};

/** The wardrobe panel: three tabs, body height/hair and the restraint slots. *//** Raised when the wardrobe panel opens or closes, so the controller can gate input. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeWardrobeOpenChanged, bool, bIsOpen);

/**
 *  Wardrobe: the bottom "衣柜(B)" entry and the panel it opens.
 *
 *  Three tabs (身体 / 外观 / 拘束). Only 身体 has content for now: a body height
 *  selector that cycles 娇小 / 普通 / 高大 and persists the value through the
 *  account service (0.9 / 1.0 / 1.1).
 */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeWardrobeWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	UMyBondageLifeWardrobeWidget(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "Wardrobe")
	void SetPanelOpen(bool bOpen);

	/** Temporarily hide the open panel (preserving tab/friend/picker state) while a restraint is being applied. */
	void SetPanelHiddenForBondage(bool bHidden);

	/** ESC：优先关闭打开中的弹层（锁输入/锁菜单/颜色选择/拘束/衣服选择），返回是否关掉了东西。 */
	bool CloseTopPopup();

	UFUNCTION(BlueprintCallable, Category = "Wardrobe")
	void TogglePanel();

	//~ Blueprint helpers: wire your own buttons in the designed layout ---------

	/** Closes the panel (for a custom close button). */
	UFUNCTION(BlueprintCallable, Category = "Wardrobe")
	void BP_ClosePanel();

	/** -1 / +1 body height step (for custom arrows). */
	UFUNCTION(BlueprintCallable, Category = "Wardrobe")
	void BP_StepHeight(int32 Delta);

	/** -1 / +1 hair style step (for custom arrows). */
	UFUNCTION(BlueprintCallable, Category = "Wardrobe")
	void BP_StepHair(int32 Delta);

	/** Switches to tab 0 / 1 / 2 (for custom tab buttons). */
	UFUNCTION(BlueprintCallable, Category = "Wardrobe")
	void BP_SelectTab(int32 TabIndex);
	UFUNCTION(BlueprintPure, Category = "Wardrobe")
	bool IsPanelOpen() const;

	/** Current body height multiplier shown by the selector. */
	UFUNCTION(BlueprintPure, Category = "Wardrobe")
	float GetDisplayedHeightScale() const;

	UPROPERTY(BlueprintAssignable, Category = "Wardrobe")
	FMyBondageLifeWardrobeOpenChanged OnPanelOpenChanged;

protected:

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** Live 3D preview shown inside W_Show_Border while the wardrobe is open. */
	void EnsureCharacterPreview();
	void EnsureCharacterPreviewLights();
	void EnsureCharacterPreviewBackground();
	void SetCharacterPreviewActive(bool bActive);
	void BindCharacterPreviewTarget(AMyBondageLifeCharacter* NewTarget);
	void HandleCharacterVisualRefreshStarted();
	void HandleCharacterVisualRefreshFinished();
	void ShowCharacterPreviewLoading(bool bVisible);
	void RefreshCharacterPreviewTarget();
	void RefreshCharacterPreviewComponents();
	void UpdateCharacterPreviewRenderTarget();
	void UpdateCharacterPreviewCamera();
	void UpdateCharacterPreviewLights();
	void UpdateCharacterPreviewBackground();
	void DestroyCharacterPreview();
	AMyBondageLifeCharacter* FindCharacterPreviewTarget();

	void RefreshBodyFromAccount();

	UFUNCTION()
	void OpenBodyPresets();

	UFUNCTION()
	void OpenOutfitPresets();

	void OpenPresets(bool bOutfit);

	UPROPERTY(Transient)
	TObjectPtr<UMyBondageLifeBodyPresetMenu> BodyPresetMenu;

	void BuildLayout();

	/** Uses the widgets provided by /Game/UI/WBP_Wardrobe instead of building them. */
	bool TryAdoptBlueprintLayout();

	/** Uses W_Picker and friends from the designed layout when present. */
	bool TryAdoptPicker();
	void WireAdoptedLayout();

	bool bBlueprintLayout = false;
	bool bLayoutBuilt = false;

	/** Called after the code-built layout exists: subclass in Blueprint to restyle. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Wardrobe")
	void OnLayoutBuilt();

	/** Shows one of the three tabs (0 body, 1 appearance, 2 restraint). */
public:
	void SelectTab(int32 TabIndex);

protected:

	/** Moves the height selector by Delta steps and persists the new value. */
	void StepHeight(int32 Delta);

	/** Rewrites the height caption from the current index. */
	void RefreshHeightLabel();

	UFUNCTION()
	void HandleOpenButtonClicked();

	UFUNCTION()
	void HandleCloseButtonClicked();

	UFUNCTION()
	void HandleBodyTabClicked();

	UFUNCTION()
	void HandleAppearanceTabClicked();

	UFUNCTION()
	void HandleRestraintTabClicked();

	UFUNCTION()
	void HandleHeightDownClicked();

	UFUNCTION()
	void HandleHeightUpClicked();

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTexture2D> WardrobeIconTexture;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCanvasPanel> RootCanvas;

	//~ Bottom entry
	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UButton> OpenButton;

	//~ Panel
	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBorder> PanelBorder;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> BodyTabLabel;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> AppearanceTabLabel;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> RestraintTabLabel;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCanvasPanel> BodyPage;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCanvasPanel> AppearancePage;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCanvasPanel> RestraintPage;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> HeightValueLabel;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UButton> HeightDownButton;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UButton> HeightUpButton;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> HeightDownLabel;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> HeightUpLabel;

	/** Greys out the arrow that would leave the allowed height range. */
	void RefreshArrowStates();

	/** Moves the hair selector by Delta steps and persists the new style. */
	void StepHair(int32 Delta);

	/** Rewrites the hair caption from the current style. */
	void RefreshHairLabel();

	void RefreshSkinLabel();

	UFUNCTION()
	void HandleSkinDownClicked();

	UFUNCTION()
	void HandleSkinUpClicked();

	UFUNCTION()
	void HandleSkinChanged(int32 InSkinId);

	/** Greys out the hair arrow that would leave the table range. */
	void RefreshHairArrowStates();

	UFUNCTION()
	void HandleHairDownClicked();

	UFUNCTION()
	void HandleHairUpClicked();

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UButton> HairDownButton;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UButton> HairUpButton;

	// 妆容
	UPROPERTY(Transient)
	TObjectPtr<UButton> MakeupDownButton;
	UPROPERTY(Transient)
	TObjectPtr<UButton> MakeupUpButton;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> MakeupValueLabel;
	int32 MakeupId = 1;

	void StepMakeup(int32 Delta);
	void RefreshMakeupLabel();
	UFUNCTION() void HandleMakeupDownClicked();
	UFUNCTION() void HandleMakeupUpClicked();

	// 眼睛
	UPROPERTY(Transient)
	TObjectPtr<UButton> EyeDownButton;
	UPROPERTY(Transient)
	TObjectPtr<UButton> EyeUpButton;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> EyeValueLabel;
	int32 EyeId = 1;

	void StepEye(int32 Delta);
	void RefreshEyeLabel();
	UFUNCTION() void HandleEyeDownClicked();
	UFUNCTION() void HandleEyeUpClicked();

	// 身体比例：乳房 / 上身 / 下身
	UPROPERTY(Transient) TObjectPtr<UButton> BreastDownButton;
	UPROPERTY(Transient) TObjectPtr<UButton> BreastUpButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> BreastValueLabel;
	UPROPERTY(Transient) TObjectPtr<UButton> WaistDownButton;
	UPROPERTY(Transient) TObjectPtr<UButton> WaistUpButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> WaistValueLabel;
	UPROPERTY(Transient) TObjectPtr<UButton> ThighDownButton;
	UPROPERTY(Transient) TObjectPtr<UButton> ThighUpButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ThighValueLabel;
	int32 BreastSizeIndex = 1;
	int32 WaistSizeIndex = 1;
	int32 ThighSizeIndex = 1;
	UPROPERTY(Transient) TObjectPtr<UButton> ButtDownButton;
	UPROPERTY(Transient) TObjectPtr<UButton> ButtUpButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ButtValueLabel;
	int32 ButtSizeIndex = 1;
	UPROPERTY(Transient) TObjectPtr<UButton> ShoulderDownButton;
	UPROPERTY(Transient) TObjectPtr<UButton> ShoulderUpButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ShoulderValueLabel;
	UPROPERTY(Transient) TObjectPtr<UButton> IdlePoseDownButton;
	UPROPERTY(Transient) TObjectPtr<UButton> IdlePoseUpButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> IdlePoseValueLabel;
	UPROPERTY(Transient) TObjectPtr<UButton> WalkPoseDownButton;
	UPROPERTY(Transient) TObjectPtr<UButton> WalkPoseUpButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> WalkPoseValueLabel;
	int32 IdlePoseIndex = 0;
	int32 WalkPoseIndex = 0;
	void RefreshPoseLabels();
	int32 ShoulderSizeIndex = 0;

	void StepBodyProportion(int32 Kind, int32 Delta);
	void RefreshBodyProportionLabels();
	UFUNCTION() void HandleBreastDownClicked();
	UFUNCTION() void HandleBreastUpClicked();
	UFUNCTION() void HandleWaistDownClicked();
	UFUNCTION() void HandleWaistUpClicked();
	UFUNCTION() void HandleThighDownClicked();
	UFUNCTION() void HandleThighUpClicked();
	UFUNCTION() void HandleButtDownClicked();
	UFUNCTION() void HandleButtUpClicked();
	void StepButtSize(int32 Delta);
	UFUNCTION() void HandleShoulderDownClicked();
	UFUNCTION() void HandleIdlePoseDownClicked();
	UFUNCTION() void HandleIdlePoseUpClicked();
	UFUNCTION() void HandleWalkPoseDownClicked();
	UFUNCTION() void HandleWalkPoseUpClicked();
	UFUNCTION() void HandleShoulderUpClicked();

	// 肤色
	UPROPERTY(Transient) TObjectPtr<UButton> SkinColorDownButton;
	UPROPERTY(Transient) TObjectPtr<UButton> SkinColorUpButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SkinColorValueLabel;
	int32 SkinColorId = 1;

	void StepSkinColor(int32 Delta);
	void RefreshSkinColorLabel();
	UFUNCTION() void HandleSkinColorDownClicked();
	UFUNCTION() void HandleSkinColorUpClicked();

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> HairDownLabel;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> HairUpLabel;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> HairValueLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SkinValueLabel;

	UPROPERTY(Transient)
	TObjectPtr<UButton> SkinDownButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> SkinUpButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SkinDownLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SkinUpLabel;

	/** Current DT_Hair style ID shown by the selector. */
	int32 HairId = 1;

	//~ Restraint slots ------------------------------------------------------

	/** Builds the 12 slot buttons plus the picker popup inside the 拘束 page. */
public:
	/** Switches the panel to another account's wardrobe (body tab disabled). */
	void EnterFriendMode(const FString& InAccount);

	/** Back to the local player wardrobe. */
	void ResetToOwnMode();

	/** Re-reads the viewed account so their own changes show up here too. */
	void SyncViewedAccount();

	FTimerHandle ViewedSyncTimer;

protected:

	bool IsFriendMode() const { return bFriendMode; }
	FString GetFriendAccount() const { return FriendAccount; }

	FString FriendAccount;
	bool bPendingFriendOpen = false;
	bool bFriendMode = false;

	void BuildRestraintSlots();

	void BuildOutfitSlots();
	void RefreshOwnOutfitPage();
	void RefreshOutfitSlots();
	void RefreshHandItemSlot();
	void OpenOutfitPicker(int32 SlotIndex);
	void OpenHandItemPicker();

	UFUNCTION()
	void HandleOutfitSlotClicked(int32 SlotIndex);

	void LogAllTexts();

	UFUNCTION()
	void HandleOutfitItemChosen(int32 SlotIndex);

	UFUNCTION()
	void HandleOutfitRemoveChosen(int32 SlotIndex);

	UFUNCTION()
	void HandleHandItemClicked();

	UFUNCTION()
	void HandleHandItemChosen(FName ItemId);

	UFUNCTION()
	void HandleHandItemRemoveChosen();

	UFUNCTION()
	void HandleHandItemChanged();

	UFUNCTION()
	void HandleAccountHandItemChanged(const FString& Account);

	UFUNCTION()
	void OpenOutfitColorPicker(int32 SlotIndex, int32 Channel);

	UFUNCTION()
	void HandleOutfitColorCommitted(int32 SlotIndex, int32 Channel, const FString& HexColor);

	UFUNCTION()
	void OpenRestraintColorPicker(int32 SlotIndex, int32 Channel);

	UFUNCTION()
	void HandleRestraintColorCommitted(int32 SlotIndex, int32 Channel, const FString& HexColor);

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeColorPickerWidget> OutfitColorPicker;

	UFUNCTION()
	void HandleOutfitsChanged();

	UFUNCTION()
	void HandleAccountOutfitsChanged(const FString& Account);

	/** 双手被拘束时不能改动衣物/他人拘束。 */
	bool IsLocalHandsRestrained() const;

	/** 当前是否允许修改自己/目标衣柜的衣物（目标衣物只允许好友修改）。 */
	bool CanEditOutfitsOfCurrentWardrobe() const;

	/** 一键脱下身上所有衣物：同时检查衣物修改权限与双手拘束。 */
	UFUNCTION()
	void HandleAutoCancelAllOutfit();

	void RefreshAutoCancelAllOutfitButton();

	UPROPERTY(Transient)
	TObjectPtr<UButton> AutoCancelAllOutfitButton;

	void NotifyBlockedByRestraint(const FString& Message, bool bShowOnHud = false);

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeRestraintSlotsWidget> RestraintGrid;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeOutfitSlotsWidget> OutfitSlots;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeOutfitPickerWidget> OutfitPicker;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeHandItemPickerWidget> HandItemPicker;

	UFUNCTION()
	void HandleGridSlotClicked(int32 SlotIndex);

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeRestraintPickerWidget> RestraintPicker;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeLockMenuWidget> LockMenuWidget;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeLockInputWidget> LockInputWidget;

	UFUNCTION()
	void HandleDesignedLockChosen(int32 LockType);

	UFUNCTION()
	void HandleDesignedLockConfirmed(int32 LockType, const FString& Text);

	UFUNCTION()
	void HandlePickerLockRequested(int32 SlotIndex);

	/** Rewrites slot icons / labels from the account equipment. */
	void RefreshRestraintSlots();

	/** Opens the item picker for one slot. */
	void OpenRestraintPicker(int32 Slot);

	/** Hides the picker again. */
	void CloseRestraintPicker();

	/** Equips an item in the slot the picker was opened for. */
	void PickRestraintItem(FName ItemId);

	friend class UMyBondageLifeWardrobeClickProxy;

	/** Slot index the picker is currently editing. */
	int32 PickerSlot = 0;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UButton>> SlotButtons;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UImage>> SlotIcons;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UTextBlock>> SlotLabels;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBorder> PickerBackdrop;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCanvasPanel> PickerGrid;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> PickerTitle;

	//~ Restraint locks ------------------------------------------------------

	/** Adds the corner lock badge + the 上锁/开锁 button to the picker. */
	void BuildLockWidgets();

	/** Re-applies lock badges on the 12 slots. */
	void RefreshLockBadges();

	/** Updates the 上锁/开锁 button for the slot the picker was opened for. */
	void RefreshLockActionButton();

	/** 上锁 when unlocked, 开锁 when locked (password locks open the popup). */
	void HandleLockAction();

	/** Whether the local player may apply this lock type to the slot owner. */
	bool IsLockTypeAllowed(int32 LockType) const;

	/** Equipment or lock state changed on the server: repaint slots and the button. */
	UFUNCTION()
	void HandleRestraintsChanged();

	/** Set by a write operation so the next refresh closes the popups once. */
	bool bClosePanelsOnNextChange = false;

	/** Panel is hidden only for the timed restraint application; restore exactly where it was. */
	bool bHiddenForBondage = false;
	ESlateVisibility SavedVisibilityForBondage = ESlateVisibility::SelfHitTestInvisible;

	/** Rewrites the picker title with the remaining lock time. */
	void UpdateLockCountdown();
	void StopLockCountdown();

	/** Plays UI_Lock_Cue (silently skipped when the asset is missing). */
	void PlayLockCue();

	FDateTime PickerLockExpiry;
	bool bPickerLockHasExpiry = false;
	int32 PickerLockType = 0;
	FTimerHandle LockCountdownTimer;

	FMyBondageLifeRestraintLock GetLockForCurrentWardrobe(int32 SlotIndex) const;
	bool CanUnlockFromWardrobe(const FMyBondageLifeRestraintLock& Lock) const;
	void OpenLockUnlock(int32 SlotIndex);
	void UpdateLockUnlock();
	UFUNCTION()
	void UnlockFromMenu();
	UFUNCTION()
	void CloseLockUnlock();

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> LockUnlockWidget;

	FTimerHandle LockUnlockTimer;
	int32 LockUnlockSlot = INDEX_NONE;
	int32 LockUnlockDisplayedType = 0;
	int32 PendingViewedSlot = INDEX_NONE;
	bool bRequestedExpiredLockRefresh = false;

	void OpenLockMenu();
	void CloseLockMenu();

	/** Opens the time / password popup for locks that need a parameter. */
	void OpenLockInput(int32 InLockType);
	void CloseLockInput();
	void ConfirmLockInput();

	/** Lock type picked in the lock menu (0 when none). */
	int32 PendingLockType = 0;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UImage>> SlotLockBadges;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UButton> LockActionButton;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> LockActionLabel;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBorder> LockMenuBackdrop;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCanvasPanel> LockMenuGrid;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> LockMenuTitle;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBorder> LockInputBackdrop;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> LockInputTitle;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> LockInputHint;

	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UEditableTextBox> LockInputBox;

	/** Index into the height presets (0 = 娇小, 1 = 普通, 2 = 高大). */
	int32 HeightIndex = 1;

	/** Keeps the per-button proxies alive. */
	UPROPERTY(Transient, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UMyBondageLifeWardrobeClickProxy>> ClickProxies;

	// Character preview (W_Show / W_Show_Border)
	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> ShowCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> ShowBorder;

	UPROPERTY(Transient)
	TObjectPtr<UImage> CharacterPreviewImage;

	UPROPERTY(Transient)
	TObjectPtr<UOverlay> CharacterPreviewRootOverlay;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> CharacterPreviewLoadingCover;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> CharacterPreviewRenderTarget;

	UPROPERTY(Transient)
	TObjectPtr<ASceneCapture2D> CharacterPreviewCapture;

	UPROPERTY(Transient)
	TObjectPtr<APointLight> CharacterPreviewKeyLight;

	UPROPERTY(Transient)
	TObjectPtr<APointLight> CharacterPreviewFillLight;

	UPROPERTY(Transient)
	TObjectPtr<APointLight> CharacterPreviewFaceLight;

	UPROPERTY(Transient)
	TObjectPtr<AStaticMeshActor> CharacterPreviewBackground;

	TWeakObjectPtr<AMyBondageLifeCharacter> CharacterPreviewTarget;
	bool bCharacterPreviewActive = false;
	bool bCharacterPreviewRefreshing = false;
	bool bCharacterPreviewLoadingVisible = false;
	float CharacterPreviewMinimumVisibleTime = 0.0f;
	float CharacterPreviewRevealDelay = 0.0f;
	float CharacterPreviewRefreshTimer = 0.0f;
	float CharacterPreviewOrbitYaw = 8.0f;
	int32 CharacterPreviewWidth = 0;
	int32 CharacterPreviewHeight = 0;
};
