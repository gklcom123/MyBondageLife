// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "MyBondageLifeRemoteWidgets.generated.h"

class UButton;
class UImage;
class UPanelWidget;
class UTextBlock;
class UTexture2D;
class UWidget;
struct FMyBondageLifeRestraintItem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FMyBondageLifeRemoteGearRequested,
	const FString&, OwnerAccount, int32, Slot, int32, NewGear, const FString&, TargetDisplayName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FMyBondageLifeRemoteAllowGroupRequested,
	const FString&, OwnerAccount, int32, Slot, int32, NewAllowGroup);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FMyBondageLifeRemotePowerRequested,
	const FString&, OwnerAccount, int32, Slot, bool, bNewIsOn, const FString&, TargetDisplayName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FMyBondageLifeRemoteShockRequested,
	const FString&, OwnerAccount, int32, Slot, const FString&, ItemId, const FString&, TargetDisplayName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeRemoteCloseRequested);

/** One worn restraint in the remote panel (WBP_RemoteRow). */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeRemoteRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	virtual TSharedRef<SWidget> RebuildWidget() override;

	void Configure(
		const FMyBondageLifeRemoteRestraintEntry& InEntry,
		const FMyBondageLifeRestraintItem& InItem,
		const FString& InOwnerAccount,
		const FString& InTargetDisplayName,
		bool bInOwnRow,
		bool bInHandsBlocked);

	UPROPERTY(BlueprintAssignable, Category = "Remote")
	FMyBondageLifeRemoteGearRequested OnGearRequested;

	UPROPERTY(BlueprintAssignable, Category = "Remote")
	FMyBondageLifeRemoteAllowGroupRequested OnAllowGroupRequested;

	UPROPERTY(BlueprintAssignable, Category = "Remote")
	FMyBondageLifeRemotePowerRequested OnPowerRequested;

	UPROPERTY(BlueprintAssignable, Category = "Remote")
	FMyBondageLifeRemoteShockRequested OnShockRequested;

	const FString& GetOwnerAccount() const { return OwnerAccount; }
	const FString& GetItemId() const { return ItemId; }
	int32 GetSlot() const { return Slot; }

protected:

	UFUNCTION()
	void HandleUpClicked();

	UFUNCTION()
	void HandleDownClicked();

	UFUNCTION()
	void HandleAllowSwitchClicked();

	UFUNCTION()
	void HandleSwitchClicked();

	UFUNCTION()
	void HandleShockClicked();

	void ApplyVisualState();

	UPROPERTY(Transient) TObjectPtr<UImage> IconImage;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> OwnerText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TipText;
	UPROPERTY(Transient) TObjectPtr<UButton> UpButton;
	UPROPERTY(Transient) TObjectPtr<UButton> DownButton;
	UPROPERTY(Transient) TObjectPtr<UButton> AllowSwitchButton;
	UPROPERTY(Transient) TObjectPtr<UButton> SwitchButton;
	UPROPERTY(Transient) TObjectPtr<UButton> SelectButton;
	UPROPERTY(Transient) TObjectPtr<UButton> EleButton;
	UPROPERTY(Transient) TObjectPtr<UWidget> EleButtonContainer;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> SwitchOnTexture;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> SwitchOffTexture;

	FString OwnerAccount;
	FString ItemId;
	FString TargetDisplayName;
	int32 Slot = 0;
	int32 Gear = 1;
	int32 MaxGear = 1;
	int32 AllowGroup = 1;
	int32 AllowGroupMin = 1;
	int32 AllowGroupMax = 1;
	bool bOwnRow = false;
	bool bCanControlGear = false;
	bool bCanChangeAllowGroup = false;
	bool bIsOn = true;
	bool bIsElectricToy = false;
	bool bHandsBlocked = false;
	bool bLayoutBuilt = false;
	bool bConfigured = false;
};

/** Remote control panel (WBP_Remote): Own / Other toy lists. */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeRemoteWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Called by the player controller right before showing the panel. */
	UFUNCTION(BlueprintCallable, Category = "Remote")
	void OpenPanel();

	UFUNCTION(BlueprintCallable, Category = "Remote")
	void RebuildRows();

	UPROPERTY(BlueprintAssignable, Category = "Remote")
	FMyBondageLifeRemoteCloseRequested OnCloseRequested;

protected:

	UFUNCTION()
	void HandleOwnClicked();

	UFUNCTION()
	void HandleOtherClicked();

	UFUNCTION()
	void HandleCloseClicked();

	UFUNCTION()
	void HandleOwnRestraintsChanged();

	UFUNCTION()
	void HandleRemoteRestraintsChanged(const FString& AccountName);

	UFUNCTION()
	void HandleRowGearRequested(const FString& OwnerAccount, int32 InSlot, int32 NewGear, const FString& TargetDisplayName);

	UFUNCTION()
	void HandleRowAllowGroupRequested(const FString& OwnerAccount, int32 InSlot, int32 NewAllowGroup);

	UFUNCTION()
	void HandleRowPowerRequested(const FString& OwnerAccount, int32 InSlot, bool bNewIsOn, const FString& TargetDisplayName);

	UFUNCTION()
	void HandleRowShockRequested(const FString& OwnerAccount, int32 InSlot, const FString& InItemId, const FString& TargetDisplayName);

	void UpdateTabButtons();

	void BindAccountDelegates();
	void UnbindAccountDelegates();
	class UMyBondageLifeAccountSubsystem* GetAccount() const;
	class AMyBondageLifeCharacter* GetLocalCharacter() const;

	void RefreshOtherAccounts();
	void ClearListRows();
	void UpdateEmptyHint();
	void AddRow(
		const FMyBondageLifeRemoteRestraintEntry& InEntry,
		const FMyBondageLifeRestraintItem& InItem,
		const FString& InOwnerAccount,
		const FString& InTargetDisplayName,
		bool bInOwnRow);
	bool IsHandsBlocked() const;

	UPROPERTY(Transient) TObjectPtr<UButton> OwnButton;
	UPROPERTY(Transient) TObjectPtr<UButton> OtherButton;
	UPROPERTY(Transient) TObjectPtr<UButton> CloseButton;
	UPROPERTY(Transient) TObjectPtr<UPanelWidget> ListBox;
	UPROPERTY(Transient) TObjectPtr<UWidget> EmptyHint;
	UPROPERTY(Transient) TObjectPtr<UWidget> EmptyHintInner;
	UPROPERTY(Transient) TArray<TObjectPtr<UMyBondageLifeRemoteRowWidget>> Rows;

	bool bLayoutBuilt = false;
	bool bDelegatesBound = false;
	bool bShowOwn = true;
	bool bRowsDirty = true;
	bool bHandsBlocked = false;
	float RefreshAccumulator = 0.0f;

	TArray<FString> OtherAccounts;
	TMap<FString, FString> OtherDisplayNames;
	FString OtherRoomSignature;
};
