// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "UI/MyBondageLifeHudEntryWidget.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "MyBondageLifePlayerController.generated.h"

class UInputMappingContext;
class UUserWidget;
class UMainSceneWidget;
class UMyBondageLifeLoginWidget;
class UMyBondageLifeHostInfoWidget;
class UMyBondageLifeNameplateLayer;
class UMyBondageLifeGameMenuWidget;
class UMyBondageLifeChatWidget;
class UMyBondageLifePlayerInfoWidget;
class UMyBondageLifeFriendListWidget;
class UMyBondageLifeWardrobeWidget;
class UMyBondageLifeSettingsWidget;
class UMyBondageLifeRemoteWidget;
class AMyBondageLifeCharacter;
class AMyBondageLifeSeatBase;

/**
 *  Player controller for the third person game.
 *
 *  Owns the front-end flow: login screen -> main menu -> in-session HUD, plus the
 *  chat, the personal info panel and the friend list. Which screen appears on
 *  BeginPlay is decided by the persistent subsystems, so the flow also survives the
 *  travel that starts or joins a room.
 */
class AMyBondageLifeDoor;
class UMyBondageLifeQTEWidget;

UENUM()
enum class EMyBondageLifeControlNotice : uint8
{
	Kneel,
	Release,
	Orgasm
};

UCLASS()
class UMyBondageLifeShopItemProxy : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<class AMyBondageLifePlayerController> Owner;

	FString ItemId;
	FString ItemType;
	FString ItemName;
	int32 TicketPrice = 0;

	UFUNCTION()
	void HandleClicked();
};


UCLASS()
class UMyBondageLifeQuestSlaveProxy : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<class AMyBondageLifePlayerController> Owner;

	FString SlaveAccount;
	FString SlaveName;

	UFUNCTION()
	void HandleClicked();
};

UCLASS()
class UMyBondageLifeQuestRowProxy : public UObject
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<class AMyBondageLifePlayerController> Owner;
	FString QuestId;
	FString SlotType;
	int32 SlotIndex = 0;
	UFUNCTION() void HandleClicked();
};

UCLASS()
class UMyBondageLifeQuestSlotProxy : public UObject
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<class AMyBondageLifePlayerController> Owner;
	FString SlotType;
	int32 SlotIndex = 0;
	bool bRemove = false;
	UFUNCTION() void HandleClicked();
};
UCLASS(abstract)
class AMyBondageLifePlayerController : public APlayerController
{
	GENERATED_BODY()

public:

	AMyBondageLifePlayerController();

	//~ Login screen ------------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "Login")
	void ShowLogin();

	UFUNCTION(BlueprintCallable, Category = "Login")
	void HideLogin();

	UFUNCTION(BlueprintPure, Category = "Login")
	bool IsLoginVisible() const;

	//~ Main menu ---------------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "MainScene")
	void ShowMainScene();

	UFUNCTION(BlueprintCallable, Category = "MainScene")
	void HideMainScene();

	UFUNCTION(BlueprintPure, Category = "MainScene")
	bool IsMainSceneVisible() const;

	//~ Session overlay ---------------------------------------------------

	/** Top-right room readout shown while in a room. */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void ShowHostInfo();

	UFUNCTION() void HandleBgmChosen(int32 BgmId);
	UFUNCTION(Server, Reliable) void ServerSetRoomBgm(int32 BgmId);
	void UpdateBgmProximity();
	bool TryOpenBgmPanel();
	class AMyBondageLifeRoomBgmActor* FindNearestBgmActor() const;
	bool CanManageRoom() const;
	UFUNCTION() void CloseBgmPanel();
	class AMyBondageLifeRoomLightActor* FindNearestRoomLightActor() const;
	bool TryOpenRoomLightPanel();
	UFUNCTION() void ConfirmRoomLight();
	UFUNCTION() void CloseRoomLightPanel();
	TWeakObjectPtr<UUserWidget> RoomLightPanel;
	TWeakObjectPtr<UWorld> RoomLightWorld;
	TMap<TWeakObjectPtr<class ULightComponentBase>, float> RoomLightBaseIntensities;
	FVector2D RoomLightLevels = FVector2D(1.0, 1.0);
	TObjectPtr<class UMyBondageLifeSitHintWidget> BgmHintWidget;
	TWeakObjectPtr<class UMyBondageLifeBgmListWidget> BgmPanel;
	TWeakObjectPtr<class AMyBondageLifeRoomBgmActor> NearBgmActor;
	TWeakObjectPtr<class UTextBlock> RoomBgmText;
	FTimerHandle BgmProximityTimer;
	bool bBgmInitDone = false;
	FTimerHandle OutlineTimer;
	TArray<TPair<TWeakObjectPtr<class UMeshComponent>, TObjectPtr<class UMaterialInterface>>> OutlinePrevOverlays;
	TArray<TWeakObjectPtr<class AActor>> OutlineTargets;
	void UpdateOutlineTrace();
	TObjectPtr<class UMaterialInstanceDynamic> OutlineMID;
	void ClearOutlineMarks();

	UFUNCTION(BlueprintCallable, Category = "Session")
	void HideHostInfo();

	//~ Nameplates ---------------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "Nameplate")
	void ShowNameplateLayer();

	UFUNCTION(BlueprintCallable, Category = "Nameplate")
	void HideNameplateLayer();

	//~ In-game menu (Escape) ----------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "GameMenu")
	void ToggleGameMenu();

	UFUNCTION(BlueprintCallable, Category = "GameMenu")
	void ShowGameMenu();

	UFUNCTION(BlueprintCallable, Category = "GameMenu")
	void HideGameMenu();

	UFUNCTION(BlueprintPure, Category = "GameMenu")
	bool IsGameMenuOpen() const;

	//~ Chat ---------------------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "Chat")
	void ShowChat();

	UFUNCTION(BlueprintCallable, Category = "Chat")
	void HideChat();

	UFUNCTION(BlueprintCallable, Category = "Chat")
	void EnterChatInputMode();

	UFUNCTION(BlueprintCallable, Category = "Chat")
	void LeaveChatInputMode(bool bClearText);

	UFUNCTION(BlueprintPure, Category = "Chat")
	bool IsChatInputActive() const { return bChatTextInput; }

	//~ Player info ---------------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "PlayerInfo")
	void ShowPlayerInfo();

	UFUNCTION(BlueprintCallable, Category = "PlayerInfo")
	void HidePlayerInfo();

	UFUNCTION(BlueprintCallable, Category = "PlayerInfo")
	void TogglePlayerInfo();

	UFUNCTION(BlueprintPure, Category = "PlayerInfo")
	bool IsPlayerInfoOpen() const;

	//~ Friends -------------------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "Friends")
	void ShowFriendList();

	UFUNCTION(BlueprintCallable, Category = "Friends")
	void HideFriendList();

	UFUNCTION(BlueprintCallable, Category = "Friends")
	void ToggleFriendList();

	UFUNCTION(BlueprintPure, Category = "Friends")
	bool IsFriendListOpen() const { return bFriendPanelOpen; }

	//~ Wardrobe -------------------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "Wardrobe")
	void ShowWardrobe();

	/** Creates the HUD entry button that opens the wardrobe. */
	UFUNCTION(BlueprintCallable, Category = "Wardrobe")
	void ShowWardrobeButton();

	/** Creates the HUD "个人信息（C）" entry. */
	UFUNCTION(BlueprintCallable, Category = "PlayerInfo")
	void ShowPlayerInfoEntry();

	UPROPERTY(EditDefaultsOnly, Category = "PlayerInfo")
	TSubclassOf<class UMyBondageLifePlayerInfoEntryWidget> PlayerInfoEntryWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifePlayerInfoEntryWidget> PlayerInfoEntryWidget;

	UPROPERTY(EditDefaultsOnly, Category = "PlayerInfo")
	int32 PlayerInfoEntryZOrder = 12;

	UPROPERTY(EditDefaultsOnly, Category = "Wardrobe")
	TSubclassOf<class UMyBondageLifeWardrobeButtonWidget> WardrobeButtonWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeWardrobeButtonWidget> WardrobeButtonWidget;

	UPROPERTY(EditDefaultsOnly, Category = "Wardrobe")
	int32 WardrobeButtonZOrder = 12;

	/** Opens the wardrobe of another account (friend), with the body tab disabled. */
	UFUNCTION(BlueprintCallable, Category = "Wardrobe")
	void OpenFriendWardrobe(const FString& InAccount);

	/** Polls the account every couple of seconds so remote gear changes apply fast. */
	void SyncRestraintsFromServer();

	FTimerHandle RestraintSyncTimer;

	UFUNCTION(BlueprintCallable, Category = "Wardrobe")
	void HideWardrobe();

	/** Opens or closes the wardrobe (B key and the bottom entry). */
	UFUNCTION(BlueprintCallable, Category = "Wardrobe")
	void ToggleWardrobe();

	UFUNCTION(BlueprintPure, Category = "Wardrobe")
	bool IsWardrobeOpen() const { return bWardrobeOpen; }

	/** Remote panel W_Ele: directly trigger an electric shock on the target. Empty account = self. */
	void RequestRestraintElectricShock(const FString& InTargetAccount, const FString& InItemId, int32 Slot,
		const FString& InTargetDisplayName);

	//~ Animation test -------------------------------------------------------

	/** Toggles the temporary restraint pose on the local character. */
	UFUNCTION(BlueprintCallable, Category = "Animation")
	void ToggleRestraintPose();

	UFUNCTION(Server, Reliable)
	void ServerSetRestraintPose(bool bActive);

	/** F9: in-game shortcut for the same toggle (the menu button is only in the menu). */
	UFUNCTION()
	void HandleRestraintTestKeyPressed();

	/** True when the menu asked for the pose before a pawn existed. */
	bool bRestraintPosePending = false;

protected:

	/** Widget class used for the login screen. */
	UPROPERTY(EditDefaultsOnly, Category = "Login")
	TSubclassOf<UMyBondageLifeLoginWidget> LoginWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UMyBondageLifeLoginWidget> LoginWidget;

	/** Widget class used for the main menu. */
	UPROPERTY(EditDefaultsOnly, Category = "MainScene")
	TSubclassOf<UMainSceneWidget> MainSceneWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UMainSceneWidget> MainSceneWidget;

	UPROPERTY(EditDefaultsOnly, Category = "Session")
	TSubclassOf<UMyBondageLifeHostInfoWidget> HostInfoWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UMyBondageLifeHostInfoWidget> HostInfoWidget;

	UPROPERTY(EditDefaultsOnly, Category = "Nameplate")
	TSubclassOf<UMyBondageLifeNameplateLayer> NameplateLayerClass;

	UPROPERTY(Transient)
	TObjectPtr<UMyBondageLifeNameplateLayer> NameplateLayer;

	UPROPERTY(EditDefaultsOnly, Category = "GameMenu")
	TSubclassOf<UMyBondageLifeGameMenuWidget> GameMenuWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UMyBondageLifeGameMenuWidget> GameMenuWidget;

	/** Stops/starts pawn input while a menu or panel is up. */
	void SetGameplayInputBlocked(bool bBlocked);

	//~ Chat ---------------------------------------------------------------

	UPROPERTY(EditDefaultsOnly, Category = "Chat")
	TSubclassOf<UMyBondageLifeChatWidget> ChatWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UMyBondageLifeChatWidget> ChatWidget;

	UFUNCTION()
	void HandleChatEnterPressed();

	UFUNCTION()
	void HandleAltPressed();

	UFUNCTION()
	void HandleAltReleased();

	UFUNCTION()
	void HandleChatMessageSubmitted(const FString& Message);

	UFUNCTION()
	void HandleChatInputEnded();

	UFUNCTION(Server, Reliable)
	void ServerSendChatMessage(const FString& Message);

	UFUNCTION(Client, Reliable)
	void ClientReceiveChatMessage(const FString& SenderAccount, const FString& SenderName, const FString& Message);

	UFUNCTION(Client, Reliable)
	void ClientReceiveSystemMessage(const FString& Message);

	friend class AMyBondageLifeGameMode;

	/** The host left the room: this client returns to the main menu. */
	UFUNCTION(Client, Reliable)
	void ClientHostLeftRoom();

	/** Client -> host keepalive; the host answers with ClientRoomHeartbeatAck. */
	UFUNCTION(Server, Unreliable)
	void ServerRoomHeartbeat(uint32 KnownRoomInfoRevision);

	UFUNCTION(Client, Unreliable)
	void ClientRoomHeartbeatAck();

	UFUNCTION(Client, Unreliable)
	void ClientSyncRoomInfo(uint32 Revision, const FString& Name, const FString& Description, int32 MaxPlayers,
		const FString& Language, int32 VisitMode, const FString& Admins);

	uint32 LastRoomInfoRevision = 0;

	/** Client-side keepalive bookkeeping (see TickRoomHeartbeat). */
	void TickRoomHeartbeat();

	/** Seconds (FPlatformTime) of the last ack from the host; 0 = never. */
	double LastHostAckSeconds = 0.0;
	double LastHeartbeatSentSeconds = 0.0;

	friend class UMyBondageLifeSessionSubsystem;

	void BroadcastSystemMessage(const FString& Message);

	FString GetDisplayCharacterName() const;

	bool bJoinNoticeSent = false;
	FString JoinNoticeName;
	TArray<FString> PendingSystemMessages;

	/** Re-applies the input mode for chat / panels / Alt mouse mode. */
	void RefreshChatInputState();

	bool bChatTextInput = false;
	bool bAltMouseMode = false;
	bool bPlayerInfoOpen = false;
	bool bFriendPanelOpen = false;

	/** Mirrors the engine's move/look ignore counters so they never drift. */
	bool bGameplayInputBlocked = false;

	/** True while an incoming friend request dialog waits for an answer. */
	bool bFriendRequestPending = false;

	/** True while the wardrobe panel is open. */
	bool bWardrobeOpen = false;

	double LastChatInputEndSeconds = 0.0;

	//~ Player info ---------------------------------------------------------

	UPROPERTY(EditDefaultsOnly, Category = "PlayerInfo")
	TSubclassOf<UMyBondageLifePlayerInfoWidget> PlayerInfoWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UMyBondageLifePlayerInfoWidget> PlayerInfoWidget;

	UFUNCTION()
	void HandlePlayerInfoOpenChanged(bool bIsOpen);

	UFUNCTION()
	void HandlePlayerInfoKeyPressed();

	UFUNCTION()
	void HandleInspectPressed();

	void UpdateNearbyCharacter();

	UPROPERTY(Transient)
	TWeakObjectPtr<AMyBondageLifeCharacter> NearbyCharacter;

	UPROPERTY(EditDefaultsOnly, Category = "PlayerInfo")
	float InteractionRange = 200.0f;

	/** Raised by the info panel when the player asks to befriend the shown character. */
	UFUNCTION()
	void HandleAddFriendRequested(const AMyBondageLifeCharacter* Target);

	//~ Friends -------------------------------------------------------------

	UPROPERTY(EditDefaultsOnly, Category = "Friends")
	TSubclassOf<UMyBondageLifeFriendListWidget> FriendListWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UMyBondageLifeFriendListWidget> FriendListWidget;

	UPROPERTY(EditDefaultsOnly, Category = "Wardrobe")
	TSubclassOf<UMyBondageLifeWardrobeWidget> WardrobeWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UMyBondageLifeWardrobeWidget> WardrobeWidget;

	UFUNCTION()
	void HandleWardrobeOpenChanged(bool bIsOpen);

	UFUNCTION()
	void HandleWardrobeKeyPressed();

	/** The stored body height changed: push it to the pawn. */
	UFUNCTION()
	void HandleHeightChanged(float NewHeightScale);

	/** The stored hair style changed: push it to the pawn. */
	UFUNCTION()
	void HandleHairChanged(int32 NewHairIndex);

	/** Sends the locally equipped restraints to the server pawn. */
	void PushRestraintsToPawn();

	/** The account equipment changed: re-apply it on the pawn. */
	UFUNCTION()
	void HandleRestraintsChanged();

	UFUNCTION(Server, Reliable)
	void ServerSetRestraints(const TArray<int32>& Slots, const TArray<FName>& Items);

	UFUNCTION(Server, Reliable)
	void ServerSetRestraintGears(const TArray<int32>& Gears);

	UFUNCTION(Server, Reliable)
	void ServerSetRestraintOnStates(const TArray<uint8>& States);

	void PushOutfitsToPawn();

	/** Sends the account hand item to the locally controlled pawn. */
	void PushHandItemToPawn();

	UFUNCTION()
	void HandleHandItemChanged();

	/** Furniture/seat interaction occupies the hands: drop the held item first. */
	void UnequipHandItemForFurnitureInteraction();

	UFUNCTION(Server, Reliable)
	void ServerSetHandItem(FName ItemId);

	void PushSkinToPawn();

	UFUNCTION()
	void PushRestraintColors();

	FTimerHandle RestraintColorSyncTimer;

	UFUNCTION()
	void HandleSkinChanged(int32 InSkinId);

	UFUNCTION(Server, Reliable)
	void ServerSetOutfits(const TArray<int32>& Slots, const TArray<FName>& Items);

	void ServerSetOutfits_Implementation(const TArray<int32>& Slots, const TArray<FName>& Items);

	UFUNCTION(Server, Reliable)
	void ServerSetOutfitColors(const TArray<FString>& Colors);

	void ServerSetOutfitColors_Implementation(const TArray<FString>& Colors);

	UFUNCTION(Server, Reliable)
	void ServerSetRestraintColors(const TArray<FString>& Colors);

	void ServerSetRestraintColors_Implementation(const TArray<FString>& Colors);

	UFUNCTION()
	void HandleOutfitsChanged();

	UFUNCTION()
	void PollOtherOutfits();

	UFUNCTION()
	void HandleAccountOutfitsChanged(const FString& Account);

	FTimerHandle OutfitPollTimer;



	//~ Contracts -----------------------------------------------------------

	/** The info panel asked to start (or formalise) a contract. */
	UFUNCTION()
	void HandleContractRequested(const AMyBondageLifeCharacter* Target, bool bFormal);

	/** Result of a contract request / respond / dissolve call. */
	UFUNCTION()
	void HandleContractActionFinished(bool bSucceeded, const FString& ErrorCode, int32 Action);

	/** An incoming contract request arrived (polling). */
	UFUNCTION()
	void HandleContractRequestReceived(const FString& RequestId, const FString& RequesterCharacterName, bool bFormal);

	/** The player answered the contract request dialog. */
	UFUNCTION()
	void HandleContractRequestAnswered(const FString& RequestId, bool bAccepted);

	/** A social dialog (menu / confirm / request) opened or closed. */
	UFUNCTION()
	void HandleSocialModalChanged(bool bIsOpen);

	/** Contract state changed: refresh the panels that show it. */
	UFUNCTION()
	void HandleContractsChanged();

	/** True while a friend menu / confirm / request dialog owns the mouse. */
	bool bSocialModalOpen = false;

	UFUNCTION()
	void HandleFriendPanelOpenChanged(bool bIsOpen);

	UFUNCTION()
	void HandleFriendRequestAnswered(bool bAccepted);

	UFUNCTION()
	void HandleFriendListKeyPressed();

	/** An incoming request arrived from the backend. */
	UFUNCTION()
	void HandleFriendRequestReceived(const FString& RequestId, const FString& RequesterCharacterName);

	/** The backend finished answering a request we received. */
	UFUNCTION()
	void HandleFriendAnswerFinished(bool bAccepted);

	/** The backend accepted (or rejected) a request we sent. */
	UFUNCTION()
	void HandleFriendRequestSent(bool bSucceeded, const FString& TargetAccount);

	/** Character name of the player we just asked to befriend, for chat feedback. */
	FString PendingAddFriendName;

	/** Legacy in-session prototype RPCs (kept for compatibility, no longer used). */
	UFUNCTION(Server, Reliable)
	void ServerSendFriendRequest(const FString& TargetAccountName);

	UFUNCTION(Server, Reliable)
	void ServerAnswerFriendRequest(const FString& RequesterAccountName, bool bAccepted);

	UFUNCTION(Client, Reliable)
	void ClientFriendRequestReceived(const FString& RequesterAccountName, const FString& RequesterCharacterName, int32 RequesterClass);

	UFUNCTION(Client, Reliable)
	void ClientFriendRequestAnswered(const FString& AnswererAccountName, const FString& AnswererCharacterName, int32 AnswererClass, bool bAccepted);

	void RefreshFriendPresence();

	FString PendingRequesterAccount;
	FString PendingRequesterName;
	int32 PendingRequesterClass = 1;

	//~ Identity ------------------------------------------------------------

	UFUNCTION()
	void HandleLoginCompleted();

	void ApplyAccountNameToPlayerState();

	void ApplyCharacterNameToPawn();

	/** Registers the Enhanced Input mapping contexts (movement / look / jump). */
	void EnsureInputSetup();

	UFUNCTION(Server, Reliable)
	void ServerSetCharacterInfo(const FString& NewCharacterName, int32 NewCharacterClass, int64 NewCreatedAtUnix, float NewHeightScale, int32 NewHairIndex);

	virtual void OnPossess(APawn* InPawn) override;
	virtual void AcknowledgePossession(APawn* InPawn) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	//~ AActor / APlayerController interface
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void UpdateCameraManager(float DeltaSeconds) override;

	void SetMenuInputMode(bool bMenuMode);

	//~ Input mapping setup ------------------------------------------------

	UPROPERTY(EditAnywhere, Category = "Input|Input Mappings")
	TArray<UInputMappingContext*> DefaultMappingContexts;

	UPROPERTY(EditAnywhere, Category = "Input|Input Mappings")
	TArray<UInputMappingContext*> MobileExcludedMappingContexts;

	UPROPERTY(EditAnywhere, Category = "Input|Touch Controls")
	TSubclassOf<UUserWidget> MobileControlsWidgetClass;

	UPROPERTY()
	TObjectPtr<UUserWidget> MobileControlsWidget;

	UPROPERTY(EditAnywhere, Config, Category = "Input|Touch Controls")
	bool bForceTouchControls = false;

	bool ShouldUseTouchControls() const;

public:

	/** 在聊天框里追加一条系统提示。 */
	UFUNCTION(BlueprintCallable, Category = "Chat")
	void ShowSystemChatMessage(const FString& Message);
	void ShowBoardcastText(const FString& Text);
	UFUNCTION(Client, Reliable)
	void ClientReceiveRoomSystemMessage(const FString& Message);

	/** 处理 / 开头的聊天指令。 */
	void ExecuteChatCommand(const FString& CommandLine);

	void PlayUIShortcutClick();

	UFUNCTION()
	void HandleEmoteKeyPressed();

	UFUNCTION()
	void HandleEmotePicked(FName EmoteId);

	void ToggleEmoteList();

	/** Remote control panel (M key and the bottom HUD entry). */
	void ToggleRemote();

	UFUNCTION()
	void HandleRemoteKeyPressed();

	UFUNCTION()
	void HandleRemotePanelClosed();

	UFUNCTION()
	void CloseRemotePanel();

	UFUNCTION()
	void HandleHudButtonClicked(EMyBondageLifeHudEntryAction Action);

	UFUNCTION()
	void CloseEmotePanel();

	/** 游戏设置（F10 打开，ESC 关闭）。 */
	void ToggleSettings();

	UFUNCTION(Server, Reliable)
	void ServerAnnounceControlChange(const FString& TargetAccount, EMyBondageLifeControlNotice Notice, int32 Level);

	// ---- 牵引 ----
	void ToggleTractionFor(const FString& TargetAccount);
	UFUNCTION()
	void HandleTractionChanged();
	void UpdateTractionFollow(float DeltaTime);
	void UpdateTractionChains(float DeltaTime);
	void ClearTractionChains();

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
	friend class FMyBondageLifeFurnitureCableTest;
#endif

	bool bTractionFollower = false;
	/** 被主人强制下跪中：禁止移动/快捷键，仅保留聊天。 */
	bool bKneelApplied = false;
	void ApplyKneelState();
	float FollowerOriginalWalkSpeed = -1.0f;
	FString TractionLeaderAccount;
	TWeakObjectPtr<AMyBondageLifeCharacter> TractionLeaderActor;
	float TractionLeaderRetrySeconds = 0.0f;
	float TractionReconcileSeconds = 0.0f;
	TWeakObjectPtr<AMyBondageLifeCharacter> ReportedTractionPawn;
	FString ReportedTractionLeader;
	float TractionVisualRefreshSeconds = 0.0f;

	struct FTractionCable
	{
		TWeakObjectPtr<AMyBondageLifeCharacter> Leader;
		TWeakObjectPtr<AActor> Actor;
	};
	TMap<TWeakObjectPtr<AMyBondageLifeCharacter>, FTractionCable> TractionCables;

	UPROPERTY()
	TSubclassOf<AActor> ChainCableClass;

	void SetFunctionButtonListVisible(bool bVisible);

	/** 统一 UI 字体：把已创建控件树里的所有 TextBlock 换成 AlimamaFangYuanTiVF-Thin-2_Font。 */
	void ApplyUIFontsPass();
	FTimerHandle UIFontTimer;
	int32 UIFontPassCount = 0;

	FString GetOwnAccountName() const;

	/** 客户端登录后把自己的账号写到角色上（服务端执行并复制）。 */
	UFUNCTION(Server, Reliable)
	void ServerAssignAccount(const FString& InAccount);

	// ---- 拘束穿戴进度 ----
	void HideWardrobeForBondage();
	void RestoreWardrobeAfterBondage();

	void StartBondageWear(int32 SlotIndex, FName ItemId, AMyBondageLifeCharacter* Target, float Duration, bool bSelfTarget, const FString& TargetAccount = FString());
	void ClientBondageStarted(float Duration, int32 Role, int32 SlotIndex, FName ItemId, const FString& BinderName, const FString& TargetName, const FString& TargetAccount);
	void ClientBondageEnded(bool bSuccess, bool bResisted, const FString& BinderName, const FString& TargetName, const FString& TargetAccount);
	void CancelBondage();

	bool bBondageUiActive = false;
	float BondageDuration = 0.0f;
	float BondageElapsed = 0.0f;
	FTimerHandle BondageProgressTimer;
	bool bBondageSelfTarget = false;
	int32 BondagePendingSlot = -1;
	FName BondagePendingItem;
	bool bBondageBinder = true;
	FString BondageBinderName;
	FString BondageTargetName;
	FString BondageTargetAccount;

	UPROPERTY(Transient)
	TObjectPtr<UMyBondageLifeSettingsWidget> SettingsWidget;

	UFUNCTION(BlueprintCallable, Category="UI")
	void ToggleRulePanelFor(const FString& TargetAccount = FString());

	void OpenRulePanelNow(const FString& TargetAccount);

	FString RuleTargetAccount;

	UFUNCTION()
	void CloseRulePanel();

	UFUNCTION()
	void HandleRuleSwitchRequested(const FString& RuleId, bool bWantEnabled);

	UFUNCTION()
	void HandleRuleDetailRequested(const FString& RuleId);

	UFUNCTION()
	void HandleRuleDetailSaved(const FString& RuleId, const FMyBondageLifeRuleDetail& Detail);

	UFUNCTION()
	void CloseRuleDetailPanel();

	UFUNCTION()
	bool HandleEscapePanels();

	UFUNCTION()
	void HandleRomanceFailed(const FString& Code, const FString& Message);

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeRuleDetailPanelWidget> RuleDetailWidget;

	UFUNCTION()
	void HandleRulesCacheChanged();

	/** 防止同一条聊天被提交两次（Enter + OnTextCommitted 会各触发一次）。 */
	FString LastSubmittedChatText;
	double LastSubmittedChatTime = 0.0;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeRulePanelWidget> RulePanelWidget;

	bool bRulePanelOpen = false;

	bool bRuleDetailOpen = false;

public:
	UFUNCTION(BlueprintCallable, Category="UI")
	void ToggleEmoteListPublic() { ToggleEmoteList(); }

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeEmoteListWidget> EmoteListWidget;

	UPROPERTY(Transient)
	TObjectPtr<UMyBondageLifeRemoteWidget> RemoteWidget;

	/** 右键点椅子：坐下 / 起身。 */
	UFUNCTION()
	void HandleInteractPressed();

	void TryToggleSitting(AMyBondageLifeSeatBase* Seat);
	bool CanUseSeat() const;
	void UpdateSeatHint(bool bShowHint);

	AMyBondageLifeSeatBase* FindNearbySeat(const AMyBondageLifeCharacter& SittingPawn) const;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeSitHintWidget> SeatHintWidget;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeHandItemHudWidget> HandItemHudWidget;

	UPROPERTY(Transient)
	TObjectPtr<class UWidgetComponent> HandItemTargetMarker;

	TWeakObjectPtr<AMyBondageLifeCharacter> HandItemTarget;
	double HandItemCooldownEndTime = 0.0;

	UFUNCTION() void HandleSitKeyPressed();

	/** Left/right click hand-item interaction against the aimed other player. */
	void HandleHandItemLeftPressed();
	void HandleHandItemRightPressed();
	void UpdateHandItemInteraction();
	void ExecuteHandItemInteraction(int32 InteractionType);
	void RemoveHandItemTargetMarker();

	/** G：靠近好友时打开对方拘束页。 */
	void HandleFriendInteractKeyPressed();

	// ---- 固定式家具（牢笼等） ----
	bool HandleFurnitureInteraction(class AMyBondageLifeFurnitureBase* Furniture);
	void UpdateFurnitureProximity();
	UFUNCTION()
	void ApplyFurnitureState();
	void RefreshFurnitureStatePeriodic();
	void RequestFurnitureOccupancy(const FString& FurnitureId, const FString& Host, bool bEnter);
	void AttachToFurniture(class AMyBondageLifeFurnitureBase* Furniture);
	void DetachFromFurniture(bool bMoveForward);
	FString GetFurnitureHostAccount() const;
	bool CanLockOccupant(const struct FMyBondageLifeFurnitureState& State) const;
	bool CanUnlockOccupant(const struct FMyBondageLifeFurnitureState& State) const;
	void ShowFurnitureHint(const FString& Text);

	TWeakObjectPtr<AActor> NearbyFurnitureInteractionTarget;
	FString NearbyFurnitureFollowerAccount;
	bool bFurnitureFollowerTransferPending = false;
	double FurnitureOccupancyDeadline = 0.0;

	/** 靠近的门。 */
	TWeakObjectPtr<AMyBondageLifeDoor> NearbyDoor;
	bool HandleDoorInteraction();
	void UpdateDoorProximity(class AMyBondageLifeCharacter* Pawn, class UMyBondageLifeAccountSubsystem* Account);
	UFUNCTION() void HandleDoorLockKeyPressed();
	UFUNCTION() void ApplyDoorStates();
	UFUNCTION(Server, Reliable) void ServerRequestDoorOpen(AMyBondageLifeDoor* Door, bool bOpen);
	UFUNCTION(Server, Reliable) void ServerRequestDoorLock(AMyBondageLifeDoor* Door, bool bLock);
	TWeakObjectPtr<class AMyBondageLifeFurnitureBase> ActiveFurniture;
	bool bInFurniture = false;

	/** 家具自动释放：上一次是否处于上锁状态。 */
	bool bWasLockedFurniture = false;

	bool bShopOpen = false;

	// ---- 商店 ----
	void ToggleShop();

	// ---- 任务 ----
	UFUNCTION() void HandleQuestKeyPressed();
	void ToggleQuest();
	void OpenQuest();
	void CloseQuest();
	UFUNCTION() void HandleQuestCloseClicked();
	UFUNCTION()
	void RefreshQuestHud();

	UFUNCTION()
	void RefreshQuestPanel();

	UFUNCTION() void RefreshQuestSlaveList();

	UFUNCTION() void RefreshSlaveQuestDetails();

	void BindQuestSlotButtons();

	UFUNCTION() void HandleAddQuestCloseClicked();
	void OpenAddQuestPanel(const FString& SlotType, int32 SlotIndex);
	void RefreshAddQuestRows();
	void AcceptQuestRow(class UMyBondageLifeQuestRowProxy* Proxy);
	void HandleQuestSlotButton(const FString& SlotType, int32 SlotIndex, bool bRemove);

	UPROPERTY(Transient) TObjectPtr<class UUserWidget> AddQuestPanelWidget;
	UPROPERTY(Transient) TArray<TObjectPtr<class UMyBondageLifeQuestRowProxy>> AddQuestRowProxies;
	UPROPERTY(Transient) TArray<TObjectPtr<class UMyBondageLifeQuestSlotProxy>> QuestSlotProxies;
	FString AddQuestSlotType;
	int32 AddQuestSlotIndex = 0;

	FString CurrentQuestSlaveAccount;
	void SelectQuestSlave(const FString& SlaveAccount, const FString& SlaveName);

	UPROPERTY(Transient) TArray<TObjectPtr<class UMyBondageLifeQuestSlaveProxy>> QuestSlaveProxies;
	void UpdateQuestRemainTime();

	bool bQuestOpen = false;

	/** BoundMove 任务：受限状态下的移动累计（秒）。 */
	float BoundMoveAccum = 0.0f;

	/** 主界面任务覆层（TAB 开关）。 */
	bool bQuestOverlayVisible = false;
	bool bQuestOverlayManuallyToggled = false;
	void SetQuestOverlayVisibility(bool bVisible);
	UFUNCTION() void ToggleQuestOverlay();
	FTimerHandle QuestRemainTimer;
	UPROPERTY(Transient) TObjectPtr<class UUserWidget> QuestPanelWidget;

	UFUNCTION()
	void HandleShopKeyPressed();
	void OpenShop();
	void CloseShop();
	void RefreshShopGrid();
	void UpdateShopMoneyText();
	void SelectShopTab(bool bOutfit, bool bTicket = false);
	void SubmitShopPurchase(const FString& ItemType, const FString& ItemId, const FString& Name,
		int64 TicketPrice, bool bConfirmed);

	UFUNCTION() void HandleShopOutfitTicketTab();
	UFUNCTION() void HandleShopRestraintTicketTab();
	UFUNCTION() void ConfirmTicketPurchase();
	UFUNCTION() void CloseTicketConfirmation();
	void HandleShopPurchaseFromProxy(class UMyBondageLifeShopItemProxy* Proxy);

	UFUNCTION()
	void HandleShopOutfitTab();

	UFUNCTION()
	void HandleShopRestraintTab();

	UFUNCTION()
	void HandleShopPurchaseFinished(bool bSuccess, const FString& ItemId, const FString& ErrorCode);

	UFUNCTION()
	void HandleShopChanged();

	UFUNCTION()
	void HandleShopCloseClicked();

	/** 自己解除拘束前先进入挣扎 QTE；返回 true 表示已经接管，不要直接脱下。 */
	bool TryStartStruggleFromSlot(int32 Slot);

	/** 三档电击玩具在运行时尝试解除：关闭衣柜、触发电击并广播惩罚。 */
	void TriggerElectricRemovalPenalty();

	UFUNCTION(Server, Reliable)
	void ServerRequestRestraintElectricShock(const FString& InTargetAccount, int32 Slot);

	UFUNCTION(Server, Reliable)
	void ServerRequestSelfElectricPenalty();

	/** 电击直接打断当前挣扎小游戏（不判定成功，也不显示失败提示）。 */
	void InterruptStruggleForElectric();

	/** 穿戴前置校验：TargetAccount 为空表示自己。返回 false 时已弹出提示。 */
	bool CanEquipRestraintFor(const FString& TargetAccount, FName ItemId);

	/** 解除前置前检查依赖物是否上锁；返回 false 时已弹出提示。 */
	bool CanRemoveRestraintFromSlot(const FString& TargetAccount, int32 Slot);

	void HandleStruggleKeyPressed(FKey Key);
	void StartStruggleRound();
	void TickStruggle();
	void CheckStruggleDirection(int32 Direction);
	void FailStruggle();
	void ExecuteStruggleFail();
	void FinishStruggle();
	void CleanupStruggle(bool bSuccess);
	void PlayStruggleEmote();

	UPROPERTY(Transient) TObjectPtr<UMyBondageLifeQTEWidget> StruggleWidget;
	bool bStruggleActive = false;
	bool bStrugglePendingFail = false;
	int32 StruggleSlot = INDEX_NONE;
	FName StruggleItemId;
	int32 StruggleRound = 0;
	int32 StruggleIndex = 0;
	float StruggleRoundDuration = 0.0f;
	float StruggleTimeLeft = 0.0f;
	TArray<int32> StruggleSequence;
	FTimerHandle StruggleTickTimer;

	UPROPERTY(Transient)
	TObjectPtr<class UUserWidget> ShopPanelWidget;

	UPROPERTY(Transient)
	TArray<TObjectPtr<class UMyBondageLifeShopItemProxy>> ShopItemProxies;

	FString ShopTab;   // "outfit" / "restraint"
	bool bShopTicketTab = false;
	bool bShopPurchasePending = false;
	bool bPendingTicketPurchase = false;
	FString PendingShopItemName;
	UPROPERTY(Transient) TObjectPtr<UUserWidget> TicketConfirmDialog;
	UPROPERTY(Transient) TObjectPtr<UMyBondageLifeShopItemProxy> TicketConfirmItem;

	void SyncFurnitureCameraPostProcess();

	bool IsInFurnitureInteraction() const { return bInFurniture; }
	void ApplyFurnitureCameraPan(const FVector2D& Axis);
	void ApplyFurnitureCameraLook(const FVector2D& Axis);
	void ApplyFurnitureCameraZoom(float DeltaFOV);

	UFUNCTION(Server, Reliable)
	void ServerSetFurnitureSound(USoundBase* Sound, FVector Location, bool bPlay);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastSetFurnitureSound(USoundBase* Sound, FVector Location, bool bPlay);

	UFUNCTION()
	void HandleFurnitureSoundFinished();

	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> FurnitureSoundComponent;
	bool bFurnitureSoundWanted = false;

	void AlignFurnitureFacingTick();
	void StartFurnitureFacingTimer();

	FTimerHandle FurnitureFacingTimer;
	int32 FurnitureFacingTicks = 0;

	UPROPERTY(Transient)
	TObjectPtr<AActor> FurnitureCameraActor;

	/** 家具固定摄像机的小范围操作基准。 */
	FTransform FurnitureCameraBaseTransform;
	FVector FurnitureCameraPanOffset = FVector::ZeroVector;
	FRotator FurnitureCameraLookOffset = FRotator::ZeroRotator;
	float FurnitureCameraBaseFOV = 90.0f;

	FString PendingFurnitureKey;

	FString LastFurnitureHint;

	TObjectPtr<class UMyBondageLifeSitHintWidget> FurnitureHintWidget;
	FTimerHandle FurnitureRefreshTimer;

	UFUNCTION()
	void HandleStandUpOnMove();

	UFUNCTION()
	void HandleSystemChatMessage(const FString& Text);
	FString LastSystemChatText;
	double LastSystemChatTime = 0.0;

	// ---------------------------------------------------------------- message center
	UFUNCTION(BlueprintCallable, Category = "Message")
	void ShowMessageHud();

	UFUNCTION(BlueprintCallable, Category = "HUD")
	void ShowMainHud();

	UFUNCTION(BlueprintCallable, Category = "HUD")
	void ShowHudEntries();

	UPROPERTY(Transient)
	TArray<TObjectPtr<class UMyBondageLifeHudButtonWidget>> HudEntries;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeRestraintStatusWidget> RestraintStatusWidget;



	UFUNCTION(BlueprintCallable, Category = "HUD")
	bool HostInMainHud(FName HostName, UUserWidget* Widget);

	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	TSubclassOf<class UMyBondageLifeMainHudWidget> MainHudWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeMainHudWidget> MainHudWidget;

	UFUNCTION(BlueprintCallable, Category = "Message")
	void ToggleMessageCenter();

	UFUNCTION(BlueprintCallable, Category = "Message")
	void SetMessageCenterOpen(bool bOpen);

	/** CantMove restraint: blocks movement and turning. */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void SetRestraintMovementBlocked(bool bBlocked);

	UPROPERTY(Transient)
	bool bRestraintMovementBlocked = false;

	UPROPERTY(Transient)
	bool bMessageCenterOpen = false;

	bool bEmotePanelOpen = false;

	bool bRemotePanelOpen = false;

	UFUNCTION()
	void HandleMessageKeyPressed();

	UFUNCTION(BlueprintCallable, Category = "Message")
	bool IsMessageCenterOpen() const;

	UFUNCTION()
	void HandleNotificationAdded(const FMyBondageLifeNotification& Notification);

	UFUNCTION()
	void PollNotifications();

	UPROPERTY(EditDefaultsOnly, Category = "Message")
	TSubclassOf<class UMyBondageLifeMessageButtonWidget> MessageButtonWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category = "Message")
	TSubclassOf<class UMyBondageLifeMessageCenterWidget> MessageCenterWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeMessageButtonWidget> MessageButtonWidget;

	UPROPERTY(Transient)
	TObjectPtr<class UMyBondageLifeMessageCenterWidget> MessageCenterWidget;

	FTimerHandle NotificationPollTimer;

	/** 性欲值：每 3 秒按所有拘束 Libido 之和增长，满 100 触发高潮。 */
	FTimerHandle SexLibidoTimer;
	float SexValue = 0.0f;

	void TickSexLibido();

	/** 40%/70% 阈值的屏幕与音效表现（本地）。 */
	void UpdateLibidoEffects(float Value);

	/** 高潮 5 秒：锁定输入、隐藏 UI、角色表现，结束后恢复。 */
	void BeginClimaxSequence();
	void EndClimaxSequence();

	bool bClimaxLocked = false;
	FTimerHandle ClimaxTimer;
	TObjectPtr<UUserWidget> ClimaxHiddenHud;
	ESlateVisibility ClimaxSavedHudVisibility = ESlateVisibility::SelfHitTestInvisible;

	/** 让循环音效持续播放（Cue 本身不循环时靠它重启）。 */
	void TickLibidoAudio();

	FTimerHandle LibidoAudioTimer;
	FTimerHandle LibidoShakeTimer;
	void PlayLibidoShake();

	int32 LibidoEffectLevel = -1;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> HeartbeatAudio;


	float ComputeLibidoSum() const;

	UFUNCTION(BlueprintImplementableEvent, Category = "Sex")
	void OnOrgasmReached();};
