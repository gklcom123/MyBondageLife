// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Network/MyBondageLifeSessionSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Network/MyBondageLifeLanTypes.h"
#include "Network/MyBondageLifeServerRoom.h"
#include "MainSceneWidget.generated.h"

class UBorder;
class UButton;
class UCanvasPanel;
class UScrollBox;
class UTextBlock;
class UVerticalBox;
class UMyBondageLifeRoomRowAction;
class UMyBondageLifeMapAction;
class UMyBondageLifeRoomSubsystem;
class UMyBondageLifeAccountSubsystem;

/** Which room list the browser is showing. */
enum class ERoomBrowserMode : uint8
{
	/** Cloud / EOS rooms provided by the room service. */
	Server,
	/** Rooms announced on the local network (test mode, no backend needed). */
	Local
};

/**
 *  Main menu, shown right after login.
 *
 *  Buttons: 创建房间 (host a LAN listen server), 加入游戏 (browse rooms found on
 *  the LAN and travel to one), 游戏设置 and 离开游戏 (placeholders for now).
 */
UCLASS()
class MYBONDAGELIFE_API UMainSceneWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	UMainSceneWidget(const FObjectInitializer& ObjectInitializer);

	/** Hosts a room through the room service (EOS). */
	UFUNCTION(BlueprintCallable, Category = "MainScene")
	void CreateRoom();

	/** Hosts a plain LAN room: listen server plus UDP announcement. */
	UFUNCTION(BlueprintCallable, Category = "MainScene")
	void CreateLocalRoom();

	/** Shows the room browser listing cloud rooms. */
	UFUNCTION(BlueprintCallable, Category = "MainScene")
	void OpenRoomBrowser();

	/** Shows the room browser listing rooms found on the local network. */
	UFUNCTION(BlueprintCallable, Category = "MainScene")
	void OpenLocalRoomBrowser();

	UFUNCTION(BlueprintCallable, Category = "MainScene")
	void CloseRoomBrowser();

	UFUNCTION(BlueprintPure, Category = "MainScene")
	bool IsRoomBrowserOpen() const;

	/** Travels to the room at the given index of the currently displayed list. */
	UFUNCTION(BlueprintCallable, Category = "MainScene")
	void JoinRoomByIndex(int32 RoomIndex);

	bool OpenHostedRoomInfo(TFunction<void()> OnClosed);
	bool CloseHostedRoomInfo();
	void SelectRoomMap(const FString& MapName);
	void RemoveHostedRoomInfo();

protected:

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	void BuildLayout();
	void BuildRoomBrowser();
	void BuildConnectingOverlay();
	void ShowConnecting();
	void HideConnecting();
	void RefreshAccountLabel();
	void JoinOnlineRoom(const FMyBondageLifeServerRoom& Room, int32 RoomIndex = INDEX_NONE);
	void OpenDedicatedPanel(bool bChooseHosting);
	void RefreshDedicatedPanel();
	void StartDedicatedStatusPolling();
	void StopDedicatedStatusPolling();
	void RunDedicatedAction(const FString& Path, const TSharedPtr<class FJsonObject>& Body);
	void ApplyDedicatedStatus(const FJsonObject& Result);
	void ShowDedicatedMessage(const FText& Message);
	UMyBondageLifeRoomSubsystem* GetRoomService() const;

	UFUNCTION() void HandleMyServersClicked();
	UFUNCTION() void HandleDedicatedPanelClose();
	UFUNCTION() void HandleDedicatedRefresh();
	UFUNCTION() void HandleDedicatedPair();
	UFUNCTION() void HandleDedicatedConfirm();
	UFUNCTION() void HandleDedicatedStop();
	UFUNCTION() void HandleDedicatedUnbind();
	UFUNCTION() void HandleDedicatedDownload();
	UFUNCTION() void HandleDedicatedChecksumDownload();
	UFUNCTION() void HandleDedicatedInstallHelp();
	UFUNCTION() void HandleDedicatedInstallHelpClose();
	UFUNCTION() void HandleDedicatedSettings();
	UFUNCTION() void HandleDedicatedStart();
	UFUNCTION() void HandleExplicitEos();
	UFUNCTION() void HandleDedicatedRoomDetails(const FMyBondageLifeServerRoom& Room);

	UPROPERTY(Transient) TObjectPtr<UBorder> DedicatedPanel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DedicatedStatusLabel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DedicatedMessageLabel;
	UPROPERTY(Transient) TObjectPtr<UButton> DedicatedEosButton;
	UPROPERTY(Transient) TObjectPtr<UButton> DedicatedStartButton;
	UPROPERTY(Transient) TObjectPtr<UButton> DedicatedPairButton;
	UPROPERTY(Transient) TObjectPtr<UButton> DedicatedConfirmButton;
	UPROPERTY(Transient) TObjectPtr<UButton> DedicatedStopButton;
	UPROPERTY(Transient) TObjectPtr<UButton> DedicatedUnbindButton;
	UPROPERTY(Transient) TObjectPtr<UButton> DedicatedDownloadButton;
	UPROPERTY(Transient) TObjectPtr<UButton> DedicatedChecksumButton;
	UPROPERTY(Transient) TObjectPtr<UButton> DedicatedInstallHelpButton;
	UPROPERTY(Transient) TObjectPtr<UBorder> DedicatedInstallHelpPanel;
	UPROPERTY(Transient) TObjectPtr<UButton> DedicatedSettingsButton;
	FString DedicatedRoomId;
	FString DedicatedBindingStatus;
	FString DedicatedRoomStatus;
	FString DedicatedPairingId;
	FString DedicatedPairingCode;
	FString DedicatedSettingsRoomId;
	bool bDedicatedSettingsMapLocked = false;
	bool bDedicatedChooseHosting = false;
	bool bDedicatedRequestPending = false;
	bool bDedicatedWaitingForRoom = false;
	bool bDedicatedDeviceOnline = false;
	bool bConfirmEosOnCreate = false;
	bool bEosSavedPassword = false;
	double DedicatedStartDeadline = 0.0;
	FTimerHandle DedicatedStatusTimer;

	/** Recreates one row per displayed room, for the current browser mode. */
	void RebuildRoomRows();

	/** Recreates the rows from the LAN discovery list. */
	void RebuildLocalRoomRows();

	/** Travels to a room discovered on the LAN. */
	void JoinLocalRoomByIndex(int32 RoomIndex);



	UFUNCTION() void HandleOnlineRoomPasswordConfirmed(const FString& Password);
	UFUNCTION() void HandleOnlineRoomPasswordCancelled();

	UPROPERTY(Transient) TObjectPtr<class UMyBondageLifePasswordDialog> OnlineRoomPasswordDialog;
	int32 PendingOnlineRoomIndex = -1;
	FString PendingOnlineRoomId;
	FString PendingOnlineRoomName;
	FString PendingOnlineRoomLanguage;
	FString PendingOnlineRoomVisitMode;
	int32 PendingOnlineRoomMaxPlayers = 8;

	/** Asks the room service for the current list. */
	void RefreshRoomList();

	/** Shared helper: fixed size button with a centered label. */
	UButton* CreateMenuButton(UVerticalBox* Parent, const FString& LabelText, float Height, bool bInteractive);

	UFUNCTION()
	void HandleCreateRoomClicked();

	/** 打开房间信息面板；bLocal=true 表示本地房间。 */
	void OpenRoomInfoPanel(bool bLocal, const FString& InDedicatedSettingsRoomId = FString());
	bool EnsureRoomInfoPanel(int32 ZOrder);
	void RequestRoomInfoSettings();
	void SetRoomInfoReady(bool bReady);
	uint32 RoomInfoRequestSerial = 0;
	bool bRoomInfoReady = false;
	bool bEditingHostedRoom = false;
	bool bRoomInfoUpdatePending = false;
	TFunction<void()> OnHostedRoomInfoClosed;

	UFUNCTION() void HandleRoomInfoCloseClicked();
	UFUNCTION() void HandleRoomInfoConfirmClicked();

	void FillRoomInfoDefaults();
	void FillRoomInfoFromRoom(const struct FMyBondageLifeServerRoom& Room);
	void BuildRoomMapList();
	void SetRoomInfoMode(bool bEditing);
	void RefreshRoomMapButtons();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMyBondageLifeMapAction>> RoomMapActions;

	FString SelectedRoomMap;
	bool bRoomMapPickedByPlayer = false;
	void HandleRoomDetailsForInfo(const FMyBondageLifeServerRoom& Room);
	bool ReadRoomInfoSettings(FMyBondageLifeRoomSettings& OutSettings, FString& OutError);
	void ShowRoomInfoError(const FString& Message);

	void BindVisitModeCheckboxes();
	void BindUidInputFilters();
	void BindRoomUidQuickAddButtons();
	enum class ERoomUidRelation : uint8 { Friend, Lover, Master };
	struct FRoomUidQuickAddRequest;
	void QuickAddRoomUids(bool bWhitelist, ERoomUidRelation Relation);
	void ResolveRoomQuickAddUids(UMyBondageLifeAccountSubsystem& Account, const TSharedRef<FRoomUidQuickAddRequest>& Request);
	void FinishRoomQuickAdd(const FRoomUidQuickAddRequest& Request);
	bool IsRoomQuickAddCurrent(uint32 Serial) const;
	bool bRoomUidQuickAddPending = false;
	TArray<TWeakObjectPtr<UButton>> RoomUidQuickAddButtons;
	UFUNCTION() void HandleQuickAddAdminFriends();
	UFUNCTION() void HandleQuickAddAdminLovers();
	UFUNCTION() void HandleQuickAddAdminContracts();
	UFUNCTION() void HandleQuickAddWhitelistFriends();
	UFUNCTION() void HandleQuickAddWhitelistLovers();
	UFUNCTION() void HandleQuickAddWhitelistContracts();
	UFUNCTION() void HandleAdminInputChanged(const FText& Text);
	UFUNCTION() void HandleWhitelistInputChanged(const FText& Text);
	UFUNCTION() void HandleBlacklistInputChanged(const FText& Text);
	UFUNCTION() void HandleVisitModeAll(bool bChecked);
	UFUNCTION() void HandleVisitModeAdmin(bool bChecked);
	UFUNCTION() void HandleVisitModeWhitelist(bool bChecked);

	UPROPERTY(Transient) TObjectPtr<class UComboBoxString> RoomLanguageCombo;

	UPROPERTY(Transient) TObjectPtr<class UUserWidget> RoomInfoWidget;
	bool bPendingLocalRoom = false;

	UFUNCTION()
	void HandleJoinGameClicked();

	UFUNCTION()
	void HandleCreateLocalRoomClicked();

	UFUNCTION()
	void HandleJoinLocalRoomClicked();

	UFUNCTION()
	void HandleSettingsClicked();

	UFUNCTION()
	void HandlePatreonClicked();

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifePatreonWidget> PatreonPanel;

	UFUNCTION()
	void HandleRedeemCodeClicked();

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeRedeemCodeWidget> RedeemCodePanel;

	UFUNCTION()
	void HandleGiftCardClicked();

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeGiftCardWidget> GiftCardPanel;

	UFUNCTION()
	void HandleLogoutClicked();

	UFUNCTION()
	void HandleQuitClicked();

	UFUNCTION()
	void HandleRefreshClicked();

	UFUNCTION()
	void HandleCloseBrowserClicked();

	UFUNCTION()
	void HandleRoomsUpdated(const TArray<FMyBondageLifeServerRoom>& Rooms);

	UFUNCTION()
	void HandleRoomListFailed(const FText& ErrorMessage);

	UFUNCTION()
	void HandleRoomsFailed(const FText& ErrorMessage);

	UFUNCTION()
	void HandleRoomJoined(const FMyBondageLifeServerRoom& Room);

	UFUNCTION()
	void HandleJoinTimeout();

	UFUNCTION()
	void HandleCancelJoinClicked();

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> AccountLabel;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> RoomBrowser;

	UPROPERTY(Transient)
	TObjectPtr<UScrollBox> RoomListBox;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> RoomListHint;
	TObjectPtr<class UEditableTextBox> RoomSearchBox;
	TObjectPtr<class UTextBlock> RoomPageLabel;
	TObjectPtr<class UButton> RoomPrevPageButton;
	TObjectPtr<class UButton> RoomNextPageButton;
	FString RoomFilterText;
	FString LastBuiltRoomFilter;
	int32 RoomPage = 0;
	static constexpr int32 RoomPageSize = 5;
	void RefreshRoomPageBar();
	UFUNCTION() void HandleRoomSearchChanged(const FText& Text);
	UFUNCTION() void HandleRoomPrevPage();
	UFUNCTION() void HandleRoomNextPage();

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> RoomBrowserTitle;

	/** Keeps the per-row click handlers alive. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMyBondageLifeRoomRowAction>> RowActions;

	/** Rooms currently shown, in display order (server mode). */
	TArray<FMyBondageLifeServerRoom> DisplayedRooms;

	/** Rooms currently shown, in display order (local mode). */
	TArray<FMyBondageLifeRoomInfo> DisplayedLocalRooms;

	/** Which list the browser is showing. */
	ERoomBrowserMode BrowserMode = ERoomBrowserMode::Server;

	/** Blocks a second join request while a travel is already in progress. */
	bool bJoinInProgress = false;

	/** Full-screen "connecting" overlay, shown while waiting for the join response. */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> ConnectingOverlay;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ConnectingLabel;

	FTimerHandle JoinTimeoutTimer;

	FTimerHandle RoomRefreshTimerHandle;
};

/**
 *  Tiny helper that lets each dynamically created room row have its own click
 *  handler (dynamic delegates cannot bind a lambda or an index).
 */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeRoomRowAction : public UObject
{
	GENERATED_BODY()

public:

	UFUNCTION()
	void HandleClicked();

	UPROPERTY()
	TWeakObjectPtr<UMainSceneWidget> OwnerWidget;

	UPROPERTY()
	int32 RoomIndex = INDEX_NONE;
};

UCLASS()
class UMyBondageLifeMapAction : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION() void HandleClicked();

	TWeakObjectPtr<UMainSceneWidget> Owner;
	TWeakObjectPtr<UButton> Button;
	FString MapName;
};
