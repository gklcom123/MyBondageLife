// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Interfaces/IHttpRequest.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Core/MyBondageLifeBodyProfile.h"
#include "MyBondageLifeAccountSubsystem.generated.h"
struct FMyBondageLifeGiftPreview;
struct FMyBondageLifeGiftReceipt;

enum class EMyBondageLifeBodyPresetAction : uint8 { Save, Apply, Clear };

/** Kinds of pending notification shown in the message center. */
UENUM(BlueprintType)
enum class EMyBondageLifeNotificationType : uint8
{
	FriendRequest UMETA(DisplayName = "好友请求"),
	ContractTrial UMETA(DisplayName = "签订临时契约"),
	ContractFormal UMETA(DisplayName = "签订契约"),
	RomanceRequest UMETA(DisplayName = "恋人申请"),
	MarriageRequest UMETA(DisplayName = "结婚申请")
};

/** One pending notification (friend request or contract request). */
USTRUCT(BlueprintType)
struct FMyBondageLifeNotification
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Notification")
	FString Id;

	UPROPERTY(BlueprintReadOnly, Category = "Notification")
	FString Account;

	UPROPERTY(BlueprintReadOnly, Category = "Notification")
	FString CharacterName;

	UPROPERTY(BlueprintReadOnly, Category = "Notification")
	EMyBondageLifeNotificationType Type = EMyBondageLifeNotificationType::FriendRequest;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeNotificationsChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeOutfitsChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeHandItemChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeSkinChanged, int32, SkinId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeDifficultyChanged, const FString&, Difficulty);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeSystemChat, const FString&, Text);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeAccountOutfitsChanged, const FString&, Account);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeAccountHandItemChanged, const FString&, Account);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeNotificationAdded, const FMyBondageLifeNotification&, Notification);

/** Raised when the account service accepted the credentials. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeAuthSucceeded);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeRulesChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeRomanceChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeTractionChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeFurnitureChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMyBondageLifeFurnitureFailed, const FString&, Code, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMyBondageLifeTractionFailed, const FString&, Code, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMyBondageLifeRomanceFailed, const FString&, Code, const FString&, Message);
DECLARE_MULTICAST_DELEGATE_TwoParams(FMyBondageLifeRoomClosed, const FString&, const FString&);

/** Raised when login/registration failed; carries a player-facing message. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeAuthFailed, const FText&, ErrorMessage);

/** Master/slave relation of one contract, seen from the signed-in player. */
UENUM(BlueprintType)
enum class EMyBondageLifeContractRole : uint8
{
	None,
	TemporaryMaster,
	TemporarySlave,
	Master,
	Slave
};

/** One contract (trial or formal) that the signed-in player takes part in. */
USTRUCT(BlueprintType)
struct FMyBondageLifeContractInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	FString ContractId;

	/** The other party: my master when Role is *Slave, my slave when it is *Master. */
	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	FString PeerAccount;

	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	FString PeerCharacterName;

	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	int32 PeerClass = 1;

	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	EMyBondageLifeContractRole Role = EMyBondageLifeContractRole::None;

	/** trialStartedAt for a trial, formalStartedAt once formal. */
	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	FDateTime Since;

	/** trialStartedAt + 72h. */
	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	FDateTime TrialEndsAt;
};

/** One romance (lover or married) of an account. */
USTRUCT(BlueprintType)
struct FMyBondageLifeRomanceEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Romance")
	FString Account;

	UPROPERTY(BlueprintReadOnly, Category = "Romance")
	FString CharacterName;

	/** lover / married */
	UPROPERTY(BlueprintReadOnly, Category = "Romance")
	FString Stage;

	UPROPERTY(BlueprintReadOnly, Category = "Romance")
	FDateTime LoverSince;

	UPROPERTY(BlueprintReadOnly, Category = "Romance")
	FDateTime MarriedAt;

	UPROPERTY(BlueprintReadOnly, Category = "Romance")
	bool bCanMarry = false;

	UPROPERTY(BlueprintReadOnly, Category = "Romance")
	FDateTime MarryAvailableAt;
};



/** 固定式家具（牢笼等）的运行时状态，来自 /furniture/state。 */
USTRUCT(BlueprintType)
struct FMyBondageLifeFurnitureState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Furniture")
	FString FurnitureId;

	UPROPERTY(BlueprintReadOnly, Category = "Furniture")
	FString Occupant;

	UPROPERTY(BlueprintReadOnly, Category = "Furniture")
	FString OccupantName;

	UPROPERTY(BlueprintReadOnly, Category = "Furniture")
	bool bLocked = false;

	UPROPERTY(BlueprintReadOnly, Category = "Furniture")
	FString LockedBy;

	UPROPERTY(BlueprintReadOnly, Category = "Furniture")
	FString HostAccount;
};

/** One entry of the friend list, as returned by GET /friends. */
USTRUCT(BlueprintType)
struct FMyBondageLifeFriendEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	FString AccountName;

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	FString CharacterName;

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	int32 CharacterClass = 1;

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	bool bOnline = false;

	/** Contract relation with this friend, as seen by the signed-in player. */
	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	EMyBondageLifeContractRole ContractRole = EMyBondageLifeContractRole::None;

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	FDateTime ContractSince;

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	FDateTime ContractTrialEndsAt;

	/** trial / formal, as reported by the service. */
	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	FString ContractStatus;

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	FString ContractId;

	/** lover / married / empty */
	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	FString RomanceStage;

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	FDateTime RomanceSince;

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	FDateTime RomanceMarriedAt;
};

/** A pending incoming friend request, as reported by the service. */
USTRUCT(BlueprintType)
struct FMyBondageLifeFriendRequest
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	FString RequestId;

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	FString Account;

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	FString CharacterName;

	UPROPERTY(BlueprintReadOnly, Category = "Friends")
	int32 CharacterClass = 1;
};

/** Structured rule parameters (server stores them as detail JSON). */
USTRUCT(BlueprintType)
struct FMyBondageLifeRuleDetail
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Rules")
	int32 Version = 1;

	UPROPERTY(BlueprintReadOnly, Category = "Rules")
	TArray<int32> Ints;

	UPROPERTY(BlueprintReadOnly, Category = "Rules")
	TArray<FString> Strings;

	UPROPERTY(BlueprintReadOnly, Category = "Rules")
	TArray<bool> Bools;

	bool IsEmpty() const { return Ints.Num() + Strings.Num() + Bools.Num() == 0; }
};

/** Public profile of any account (GET /users/{account}). */
USTRUCT(BlueprintType)
struct FMyBondageLifeUserProfile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	FString Account;

	/** 服务端用户 ID（短 UID，用于展示与规则配置）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	FString Uid;

	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	FString CharacterName;

	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	int32 CharacterClass = 1;

	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	FDateTime CreatedAt;

	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	bool bOnline = false;

	/** 允许非好友玩家给自己添加/管理拘束。 */
	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	bool bAllowAllBondage = false;

	/** True when this character is somebody's slave (trial or formal). */
	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	bool bHasMaster = false;

	/** True when that relation is already formal. */
	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	bool bMasterIsFormal = false;

	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	FString MasterAccount;

	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	FString MasterCharacterName;

	/** trialStartedAt, or formalStartedAt for a formal contract. */
	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	FDateTime ContractSince;

	/** Hair style ID worn by this character. */
	UPROPERTY(BlueprintReadOnly, Category = "Contract")
	int32 HairIndex = 1;
	int32 MakeupIndex = 1;
	int32 EyeIndex = 1;
	int32 BreastIndex = 1;
	int32 WaistIndex = 1;
	int32 ThighIndex = 1;
	int32 ShoulderIndex = 0;
	int32 IdlePose = 0;
	int32 WalkPose = 0;
	int32 OrgasmControl = 1;
	bool bKneelForced = false;
	FString KneelForcedBy;
	int32 SkinColorIndex = 1;
	int32 LastBgmId = 1;

	int32 SkinId = 1;

	FString Difficulty = TEXT("normal");
	bool bCanChangeDifficulty = true;
	int32 DifficultyCooldownSeconds = 0;
	int32 SafewordCooldownSeconds = 0;
	double SafewordCooldownEndSeconds = 0.0;
	int32 GetSafewordCooldownRemaining() const;
	bool IsSafewordReady() const { return GetSafewordCooldownRemaining() <= 0; }
};

/** Raised whenever the local friend list changes. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeFriendsChanged);

/** Raised when an incoming friend request arrives (polling). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMyBondageLifeFriendRequestReceived, const FString&, RequestId, const FString&, RequesterCharacterName);

/** Raised after we answered a friend request. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeFriendAnswerEvent, bool, bAccepted);

/** Raised after we sent a friend request. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMyBondageLifeFriendRequestSent, bool, bSucceeded, const FString&, TargetAccount);

/** Raised when the local contract state changed (after refresh or after an action). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeContractsChanged);

/** Raised when an incoming contract request arrives (polling). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FMyBondageLifeContractRequestReceived, const FString&, RequestId, const FString&, RequesterCharacterName, bool, bFormal);

/** Raised after a contract action (request / respond / dissolve). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FMyBondageLifeContractActionResult, bool, bSucceeded, const FString&, ErrorCode, int32, Action);

/** Raised when the stored body height changed (0.9 / 1.0 / 1.1). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeHeightChanged, float, NewHeightScale);

/** Raised when the stored hair style changed (1 based DT_Hair ID). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeHairChanged, int32, NewHairIndex);

/** Raised when the equipped restraints changed. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeRestraintsChanged);
/** A remote-panel snapshot for one account was refreshed. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeRemoteRestraintsChanged, const FString&, AccountName);

/** Lock state of one restraint slot, as computed by the server. */
USTRUCT(BlueprintType)
struct FMyBondageLifeRestraintLock
{
	GENERATED_BODY()

	/** 1 master, 2 master timed, 3 padlock, 4 password, 5 timed. */
	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	int32 LockType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	FString LockedBy;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	FString LockedByName;

	/** Only meaningful when bHasExpiry is true. */
	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	FDateTime ExpiresAt;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	bool bHasExpiry = false;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	bool bCanUnlock = false;

	/** MASTER_ONLY / NOT_YOUR_LOCK / PASSWORD_REQUIRED / TIMED_LOCKED, empty when unlockable. */
	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	FString UnlockReason;
};

/** One worn restraint as seen by the remote panel for another account. */
USTRUCT(BlueprintType)
struct FMyBondageLifeRemoteRestraintEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	int32 Slot = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	FString ItemId;

	/** Current gear, 1..3. */
	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	int32 Gear = 1;

	/** Current remote audience: 1=A, 2=B, 3=C, 4=D. */
	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	int32 AllowGroup = 1;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	bool bCanControlGear = false;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	bool bCanChangeAllowGroup = false;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	int32 AllowGroupMin = 4;

	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	int32 AllowGroupMax = 4;

	/** Whether this restraint is powered on. */
	UPROPERTY(BlueprintReadOnly, Category = "Restraint")
	bool bIsOn = true;
};

/** Raised when a public profile was fetched or refreshed. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeUserProfileUpdated, const FString&, Account);

/**
 *  Talks to the account service (register / login), keeps the signed-in state and
 *  owns the friend list, which is served by the friends endpoints.
 *
 *  Every backend error is translated into a Chinese message before it reaches the
 *  UI, so the login screen only has to display what it is given.
 */
USTRUCT(BlueprintType)
struct FMyBondageLifeQuestEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) int32 Slot = 0;
	UPROPERTY(BlueprintReadOnly) FString QuestId;
	UPROPERTY(BlueprintReadOnly) FString QuestString;
	UPROPERTY(BlueprintReadOnly) FString Name;
	UPROPERTY(BlueprintReadOnly) FString Description;
	UPROPERTY(BlueprintReadOnly) int32 Progress = 0;
	UPROPERTY(BlueprintReadOnly) int32 Times = 0;
	UPROPERTY(BlueprintReadOnly) bool bCompleted = false;
	UPROPERTY(BlueprintReadOnly) int32 RewardMoney = 0;

	bool IsValid() const { return !QuestId.IsEmpty(); }
};
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeShopChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FMyBondageLifeShopPurchaseFinished, bool, bSuccess, const FString&, ItemId, const FString&, ErrorCode);


/** 一扇门的服务端状态。 */
USTRUCT()
struct FMyBondageLifeDoorState
{
	GENERATED_BODY()

	UPROPERTY() FString DoorName;
	UPROPERTY() bool bOpen = false;
	UPROPERTY() bool bLocked = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMyBondageLifeDoorsChanged);
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeAccountSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:

	/** Base URL of the account service (from Config/ServerConfig.ini). */
	static FString GetServerUrl();

	/** Signs in against the server; the outcome arrives through the delegates. */
	UFUNCTION(BlueprintCallable, Category = "Account")
	void RequestLogin(const FString& Account, const FString& Password);

	/** Registers a new account; on success the player is signed in directly. */
	UFUNCTION(BlueprintCallable, Category = "Account")
	void RequestRegister(const FString& Account, const FString& Password, const FString& InCharacterName, int32 InCharacterClass);

	UFUNCTION(BlueprintCallable, Category = "Account")
	void LogOut();

	UFUNCTION(BlueprintPure, Category = "Account")
	bool IsLoggedIn() const { return bLoggedIn; }

	/** True while an auth request is on the wire (buttons should be disabled). */
	UFUNCTION(BlueprintPure, Category = "Account")
	bool IsAuthRequestInFlight() const { return bAuthInFlight; }

	UFUNCTION(BlueprintPure, Category = "Account")
	FString GetAccountName() const { return AccountName; }

	UFUNCTION(BlueprintPure, Category = "Account")
	FString GetAccountId() const { return AccountId; }

	UFUNCTION(BlueprintPure, Category = "Account")
	FString GetCharacterName() const { return CharacterName; }

	UFUNCTION(BlueprintPure, Category = "Account")
	int32 GetCharacterClass() const { return CharacterClass; }

	/** 自己是否允许非好友玩家给自己添加/管理拘束。 */
	UFUNCTION(BlueprintPure, Category = "Account")
	bool IsAllowAllBondageEnabled() const { return bAllowAllBondage; }

	/** 修改自己的 allowAllBondage 设置（PATCH /users/me）。 */
	void SetAllowAllBondage(bool bEnabled, TFunction<void(bool)> OnDone = nullptr);

	/** JWT returned by the service, also used for the friend endpoints. */
	UFUNCTION(BlueprintPure, Category = "Account")
	FString GetToken() const { return Token; }
	//~ Realtime (WebSocket) -------------------------------------------------

	/** Opens ws://.../realtime; called after login. */
	virtual void Deinitialize() override;

	void ConnectRealtime();
	void DisconnectRealtime();

	UFUNCTION(BlueprintPure, Category = "Realtime")
	bool IsRealtimeConnected() const { return bRealtimeConnected; }

	/** True while the socket is up, i.e. polling can be skipped. */
	TSharedPtr<class IWebSocket> RealtimeSocket;
	bool bRealtimeConnected = false;
	int32 RealtimeRetryIndex = 0;
	FTimerHandle RealtimeReconnectTimer;

	void HandleRealtimeMessage(const FString& InMessage);
	void ScheduleRealtimeReconnect();

	/** Account creation time reported by the service (UTC). */
	UFUNCTION(BlueprintPure, Category = "Account")
	FDateTime GetCreatedAt() const { return CreatedAt; }

	/** Body height multiplier stored for this account: 0.9 / 1.0 / 1.1. */
	UFUNCTION(BlueprintPure, Category = "Account")
	float GetHeightScale() const { return HeightScale; }

	/** PATCH /users/me - persists a new body height and applies it locally. */
	UFUNCTION(BlueprintCallable, Category = "Account")
	void RequestUpdateHeight(float NewHeightScale);

	/** Hair style ID stored for this account (1 based, matches DT_Hair ID). */
	UFUNCTION(BlueprintPure, Category = "Account")
	int32 GetHairIndex() const { return HairIndex; }

	/** 当前妆容编号（DT_Makeup.ID）。 */
	int32 GetMakeupIndex() const { return MakeupIndex; }

	/** 保存妆容编号到服务端（PATCH /users/me/makeup）。 */
	void RequestUpdateMakeup(int32 NewMakeupIndex);

	/** 当前眼睛编号（DT_Eye.ID）。 */
	int32 GetEyeIndex() const { return EyeIndex; }

	/** 保存眼睛编号到服务端（PATCH /users/me/eye）。 */
	void RequestUpdateEye(int32 NewEyeIndex);

	/** 身体比例序号（0=小,1=正常,2=大,3=超大）。 */
	int32 GetBreastIndex() const { return BreastIndex; }
	int32 GetWaistIndex() const { return WaistIndex; }
	int32 GetThighIndex() const { return ThighIndex; }
	int32 GetButtIndex() const { return ButtIndex; }
	int32 GetShoulderIndex() const { return ShoulderIndex; }
	int32 GetOrgasmControl() const { return OrgasmControl; }
	static const TCHAR* GetOrgasmControlLabel(int32 Level);
	bool IsKneelForced() const { return bKneelForced; }
	FString GetKneelForcedBy() const { return KneelForcedBy; }
	void RequestSetOrgasmControl(const FString& TargetAccount, int32 Level);
	void RequestSetKneel(const FString& TargetAccount, bool bForce);
	void ApplyOrgasmEvent(const FString& TargetAccount, int32 Level);
	void ApplyKneelEvent(const FString& TargetAccount, bool bForced, const FString& ByAccount);
	DECLARE_MULTICAST_DELEGATE(FOnControlStateChanged);
	FOnControlStateChanged OnControlStateChanged;
	int32 GetIdlePose() const { return IdlePose; }
	int32 GetWalkPose() const { return WalkPose; }
	void RequestUpdatePoses(int32 NewIdlePose, int32 NewWalkPose);

	static constexpr int32 BodyPresetSlotCount = 3;
	static constexpr int32 BodyPresetNameLimit = 8;
	void ListPresets(bool bOutfit, TFunction<void(const TArray<FString>& Names, const FText& Error)> OnDone);
	void ChangePreset(bool bOutfit, EMyBondageLifeBodyPresetAction Action, int32 Slot, const FString& Name,
		TFunction<void(const FString& SavedName, const FText& Error)> OnDone);
	FMyBondageLifeBodyProfile GetBodyProfile() const;
	DECLARE_MULTICAST_DELEGATE(FOnBodyPresetApplied);
	FOnBodyPresetApplied OnBodyPresetApplied;

	/** NewShoulder < 0 表示本次不修改肩宽。 */
	void RequestUpdateButtIndex(int32 NewIndex);
	void RequestUpdateBodyProportions(int32 NewBreast, int32 NewWaist, int32 NewThigh, int32 NewShoulder = -1);

	int32 GetSkinColorIndex() const { return SkinColorIndex; }
	int32 GetLastBgmId() const { return LastBgmId; }
	void RequestUpdateRoomBgm(int32 NewBgmId);
	void RequestUpdateSkinColor(int32 NewSkinColorIndex);

	/** PATCH /users/me - persists a new hair style and applies it locally. */
	UFUNCTION(BlueprintCallable, Category = "Account")
	void RequestUpdateHair(int32 NewHairIndex);

	UFUNCTION(BlueprintCallable, Category = "Profile")
	void RequestUpdateSkin(int32 NewSkinId);

	// ---------------------------------------------------------------- difficulty
	UFUNCTION(BlueprintCallable, Category = "Difficulty")
	void RequestSetDifficulty(const FString& NewDifficulty);

	UFUNCTION(BlueprintCallable, Category = "Difficulty")
	void RequestSafeword();

	UFUNCTION(BlueprintCallable, Category = "Emote")
	void BroadcastEmote(const FString& EmoteId, const FString& EmoteName);

	/** 广播一条整句系统消息（复用表情接口的 text 覆盖；服务端未部署时自动回退）。 */
	UFUNCTION(BlueprintCallable, Category = "Emote")
	void BroadcastSystemText(const FString& Text, const FString& EmoteId);

	// ---------------------------------------------------------------- slave rules
	UFUNCTION(BlueprintCallable, Category = "Rules")
	void RefreshRules(const FString& InAccount = FString());

	/** Fetches rules of a target account ('me' when empty) and reports success. */
	void RefreshRulesFor(const FString& InAccount, TFunction<void(bool bOk)> OnDone);

	UFUNCTION(BlueprintCallable, Category = "Rules")
	void SetRule(const FString& InAccount, const FString& RuleId, bool bEnabled, const FString& DetailJson);

	UFUNCTION(BlueprintPure, Category = "Rules")
	bool IsRuleEnabled(const FString& RuleId) const { return EnabledRules.Contains(RuleId); }

	UFUNCTION(BlueprintPure, Category = "Rules")
	bool CanEditRules() const { return bRulesCanEdit; }

	UFUNCTION(BlueprintPure, Category = "Rules")
	bool HasMasterAccount() const { return bHasMasterAccount; }

	bool bHasMasterAccount = false;

	UFUNCTION(BlueprintPure, Category = "Rules")
	FString GetRuleDetail(const FString& RuleId) const;

	bool GetRuleDetailStruct(const FString& RuleId, FMyBondageLifeRuleDetail& Out) const;

	bool IsRuleEnabledViewed(const FString& RuleId) const { return ViewedEnabledRules.Contains(RuleId); }

	bool GetRuleDetailStructViewed(const FString& RuleId, FMyBondageLifeRuleDetail& Out) const;

	void SetRuleDetail(const FString& InAccount, const FString& RuleId, const FMyBondageLifeRuleDetail& Detail);

	FString GetOwnUid() const;

	// ---------------------------------------------------------------- romance
	UFUNCTION(BlueprintCallable, Category = "Romance")
	void RequestRomance(const FString& TargetAccount);

	UFUNCTION(BlueprintCallable, Category = "Romance")
	void RequestMarriage(const FString& TargetAccount);

	UFUNCTION(BlueprintCallable, Category = "Romance")
	void RefreshRomances(const FString& InAccount = FString());

	void RespondToRomanceRequest(const FString& RequestId, bool bAccept);

	// ---- 牵引 ----
	void StartTraction(const FString& TargetAccount, TFunction<void()> OnStarted);
	bool CanStartTraction() const { return TractionFollowers.IsEmpty() && !bTractionStartPending; }
	bool HasTractionFollower(const FString& TargetAccount) const;
	void StopTraction(const FString& TargetAccount);
	void RefreshTractionState();

	const TArray<FString>& GetTractionFollowers() const { return TractionFollowers; }

	// ---- 固定式家具 ----
	void RefreshFurnitureState(const FString& HostAccount);

	/** 读取某个房主房间内所有门的状态。 */
	void RefreshDoorStates(const FString& HostAccount);
	const TArray<FMyBondageLifeDoorState>& GetDoorStates() const { return DoorStates; }
	const FMyBondageLifeDoorState* FindDoor(const FString& DoorName) const;
	void RequestDoorOpen(const FString& HostAccount, const FString& DoorName, bool bOpen);
	void RequestDoorLock(const FString& HostAccount, const FString& DoorName, bool bLocked);
	void SetFurnitureOccupancy(const FString& FurnitureId, const FString& HostAccount, bool bEnter,
		TFunction<void(bool, const FString&)> OnDone);
	void EnterFurnitureWithFollower(const FString& FurnitureId, const FString& HostAccount,
		const FString& TargetAccount, TFunction<void(bool)> OnDone);
	void LockFurniture(const FString& FurnitureId, const FString& HostAccount);
	void UnlockFurniture(const FString& FurnitureId, const FString& HostAccount);

	const TArray<FMyBondageLifeFurnitureState>& GetFurnitureStates() const { return FurnitureStates; }
	const FMyBondageLifeFurnitureState* FindFurniture(const FString& FurnitureId) const;

	// ---- 商店（第一期：仅拥有判定）----
	/** 拉取已购买的道具（免费道具由客户端按 Price=0 判定）。 */
	void RefreshShopOwnership();

	bool OwnsOutfitForAccount(const FString& Owner, FName ItemId) const;
	void RefreshOutfitOwnershipForAccount(const FString& Owner);
	bool HasOutfitOwnershipForAccount(const FString& Owner) const;
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnTargetOutfitOwnershipChanged, const FString&);
	FOnTargetOutfitOwnershipChanged OnTargetOutfitOwnershipChanged;

	bool OwnsRestraint(FName ItemId) const;

	/** 金币余额（来自 GET /shop/state）。 */
	int64 GetMoney() const { return Money; }

	/** 刷新金币与已购列表。 */
	void RefreshShopState();

	// ---- 任务 ----
	void RefreshQuests();

	/** 主人查看某奴隶的任务。 */
	void RequestSlaveQuests(const FString& SlaveAccount);

	void AssignSlaveQuest(const FString& SlaveAccount, const FString& SlotType, int32 SlotIndex, const FString& QuestId);
	void RemoveSlaveQuest(const FString& SlaveAccount, const FString& SlotType, int32 SlotIndex);

	UPROPERTY(BlueprintAssignable) FMyBondageLifeShopChanged OnSlaveQuestsChanged;

	UPROPERTY(BlueprintReadOnly) FString SlaveQuestsAccount;
	UPROPERTY(BlueprintReadOnly) TArray<FMyBondageLifeQuestEntry> SlaveDailyQuests;
	UPROPERTY(BlueprintReadOnly) FMyBondageLifeQuestEntry SlaveWeeklyQuest;
	void ReportQuestProgress(const FString& QuestString);

	UPROPERTY(BlueprintAssignable) FMyBondageLifeShopChanged OnQuestsChanged;

	UPROPERTY(BlueprintReadOnly) bool bHasQuestMaster = false;
	UPROPERTY(BlueprintReadOnly) FString QuestMasterAccount;
	UPROPERTY(BlueprintReadOnly) int32 QuestRemainSeconds = 0;
	UPROPERTY(BlueprintReadOnly) TArray<FMyBondageLifeQuestEntry> DailyQuests;
	UPROPERTY(BlueprintReadOnly) FMyBondageLifeQuestEntry WeeklyQuest;

	/** 查询当前在线人数（登录界面用，无需鉴权）。 */
	void RequestOnlineCount(TFunction<void(int32)> OnResult);

	/** 购买：成功/失败通过 OnShopPurchaseFinished 通知。 */
	void PurchaseShopItem(const FString& ItemType, const FString& ItemId, const FString& RequestId,
		const FString& Currency, int64 ExpectedPrice = 0);
	void RefreshShopCatalog();
	void RedeemWalletCode(const FString& Code,
		TFunction<void(bool, int32, int64, const FString&, const FString&)> OnDone);

	void PreviewGiftCard(const FString& Code,
		TFunction<void(bool, int32, const FString&, const FMyBondageLifeGiftPreview&)> OnDone);
	void RedeemGiftCard(const FString& Code, const FString& OptionId,
		TFunction<void(bool, int32, const FString&, const FMyBondageLifeGiftReceipt&)> OnDone);
	int64 GetSupporterCoinBalance() const { return SupporterCoinBalance; }
	bool SupportsTicketPriceConfirmation() const { return bSupportsTicketPriceConfirmation; }
	const TPair<int64, FString>* FindShopOffer(const FString& Type, const FString& Id) const
	{
		return ShopOffers.Find(Type + TEXT("/") + Id);
	}


	UPROPERTY(BlueprintAssignable, Category = "Shop")
	FMyBondageLifeShopChanged OnShopChanged;

	UPROPERTY(BlueprintAssignable, Category = "Shop")
	FMyBondageLifeShopPurchaseFinished OnShopPurchaseFinished;

	int64 Money = 0;
	bool OwnsOutfit(FName ItemId) const;

	TSet<FString> OwnedRestraintIds;
	TSet<FString> OwnedOutfitIds;
	const FString& GetFurnitureHostAccount() const { return FurnitureHostAccount; }

	UPROPERTY(BlueprintAssignable, Category = "Furniture")
	FMyBondageLifeFurnitureChanged OnFurnitureChanged;
	UPROPERTY(BlueprintAssignable) FMyBondageLifeDoorsChanged OnDoorsChanged;

	UPROPERTY(BlueprintAssignable, Category = "Furniture")
	FMyBondageLifeFurnitureFailed OnFurnitureFailed;

	TArray<FMyBondageLifeFurnitureState> FurnitureStates;
	TArray<FMyBondageLifeDoorState> DoorStates;
	FString DoorHostAccount;
	FString FurnitureHostAccount;
	FString GetTractionLeader() const { return TractionLeader; }

	UPROPERTY(BlueprintAssignable, Category = "Traction")
	FMyBondageLifeTractionChanged OnTractionChanged;

	UPROPERTY(BlueprintAssignable, Category = "Traction")
	FMyBondageLifeTractionFailed OnTractionFailed;

	TArray<FString> TractionFollowers;
	bool bTractionStartPending = false;
	uint64 FurnitureRequestSequence = 0;
	uint64 AppliedFurnitureRequestSequence = 0;
	FString TractionLeader;
	uint64 TractionRequestSequence = 0;
	uint64 AppliedTractionRequestSequence = 0;

	UFUNCTION(BlueprintPure, Category = "Romance")
	TArray<FMyBondageLifeRomanceEntry> GetOwnRomances() const { return OwnRomances; }

	UFUNCTION(BlueprintPure, Category = "Romance")
	TArray<FMyBondageLifeRomanceEntry> GetViewedRomances() const { return ViewedRomances; }

	UPROPERTY(BlueprintAssignable, Category = "Romance")
	FMyBondageLifeRomanceChanged OnRomancesChanged;

	UPROPERTY(BlueprintAssignable, Category = "Romance")
	FMyBondageLifeRomanceFailed OnRomanceActionFailed;

	TArray<FMyBondageLifeRomanceEntry> OwnRomances;

	/** requestId -> (characterName|kind) for chat feedback. */
	TMap<FString, FString> RomanceRequestInfo;

	TArray<FMyBondageLifeRomanceEntry> ViewedRomances;

	UPROPERTY(BlueprintAssignable, Category = "Rules")
	FMyBondageLifeRulesChanged OnRulesChanged;

	/** Host-side notification that the advertised room was closed by the server. */
	FMyBondageLifeRoomClosed OnRoomClosed;

	void AnnounceRestraintChange(const FString& Target, const FString& ItemId, bool bEquipped);
	void AnnounceLockChange(const FString& Target, int32 Slot, int32 LockType, const FString& ItemId);
	void ClearOwnActiveRules();
	uint64 OwnRuleRefreshRevision = 0;
	TSet<FString> EnabledRules;              // own (effects)
	TSet<FString> ViewedEnabledRules;        // viewed account (panel)
	TMap<FString, FString> ViewedRuleDetailJson;
	TMap<FString, FString> RuleDetailJson;
	FString ViewedRulesAccount;
	uint64 ViewedRuleRefreshRevision = 0;
	bool bRulesCanEdit = false;
	FString RulesMasterAccount;

	UFUNCTION(BlueprintPure, Category = "Difficulty")
	FString GetDifficulty() const { return Difficulty; }

	UFUNCTION(BlueprintPure, Category = "Difficulty")
	bool GetCanChangeDifficulty() const { return bCanChangeDifficulty; }

	UFUNCTION(BlueprintPure, Category = "Difficulty")
	int32 GetDifficultyCooldownSeconds() const { return DifficultyCooldownSeconds; }
	int32 GetSafewordCooldownRemaining() const;
	bool IsSafewordReady() const { return GetSafewordCooldownRemaining() <= 0; }

	UFUNCTION(BlueprintPure, Category = "Difficulty")
	FString GetDifficultyCooldownText() const;

	UPROPERTY(BlueprintAssignable, Category = "Difficulty")
	FMyBondageLifeDifficultyChanged OnDifficultyChanged;

	UPROPERTY(BlueprintAssignable, Category = "Difficulty")
	FMyBondageLifeSystemChat OnSystemChatMessage;

	TArray<FString> TakePendingPersonalSystemMessages() { return MoveTemp(PendingPersonalSystemMessages); }

	UFUNCTION(BlueprintPure, Category = "Profile")
	int32 GetSkinId() const { return SkinId; }

	UPROPERTY(BlueprintAssignable, Category = "Profile")
	FMyBondageLifeSkinChanged OnSkinChanged;

	//~ Restraints ---------------------------------------------------------

	/** GET /users/me/restraints */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void RefreshRestraints();

	/** PUT /users/me/restraints/{slot} */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void EquipRestraint(int32 Slot, const FString& ItemId);

	/** DELETE /users/me/restraints/{slot} */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void UnequipRestraint(int32 Slot);

	/** Item id equipped in a slot (empty when nothing is worn). */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	FString GetEquippedRestraint(int32 Slot) const;

	/** Current gear (1..3) of the worn restraint in a slot; default 1. */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	int32 GetEquippedRestraintGear(int32 Slot) const;

	/** Current remote audience (1..4) of the worn restraint in a slot; default 1. */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	int32 GetEquippedRestraintAllowGroup(int32 Slot) const;

	/** Whether the worn restraint in a slot is powered on; default true. */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	bool GetEquippedRestraintIsOn(int32 Slot) const;

	//~ Restraint locks -----------------------------------------------------

	/** True when the slot currently carries an active lock. */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	bool HasRestraintLock(int32 Slot) const;

	/** Lock state of a slot (LockType 0 when unlocked). */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	FMyBondageLifeRestraintLock GetRestraintLock(int32 Slot) const;

	/** POST /users/{account}/restraints/{slot}/lock */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void LockRestraint(int32 Slot, int32 LockType, int32 DurationSeconds, const FString& Password);

	/** DELETE /users/{account}/restraints/{slot}/lock */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void UnlockRestraint(int32 Slot, const FString& Password);

	/** Slot -> item id for everything currently worn. */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	TMap<int32, FString> GetEquippedRestraints() const { return EquippedRestraints; }

	UPROPERTY(BlueprintAssignable, Category = "Restraint")
	FMyBondageLifeRestraintsChanged OnRestraintsChanged;

	UPROPERTY(BlueprintAssignable, Category = "Restraint")
	FMyBondageLifeRemoteRestraintsChanged OnRemoteRestraintsChanged;

	UPROPERTY(BlueprintAssignable, Category = "Account")
	FMyBondageLifeHairChanged OnHairChanged;

	UPROPERTY(BlueprintAssignable, Category = "Account")
	FMyBondageLifeHairChanged OnMakeupChanged;
	FMyBondageLifeHairChanged OnEyeChanged;

	UPROPERTY(BlueprintAssignable, Category = "Account")
	FMyBondageLifeHeightChanged OnHeightChanged;

	/** Character class as a player-facing label: 支配者 / 转换者 / 臣服者 / 奴隶. */
	UFUNCTION(BlueprintPure, Category = "Account")
	FString GetCharacterClassLabel() const;

	/** Same mapping for any class value, including other players' characters. */
	static FString MakeCharacterClassLabel(int32 ClassValue);

	/** Room name suggested when this account creates a room. */
	UFUNCTION(BlueprintPure, Category = "Account")
	FString GetDefaultRoomName() const;

	//~ Friends -----------------------------------------------------------

	UFUNCTION(BlueprintPure, Category = "Friends")
	TArray<FMyBondageLifeFriendEntry> GetFriends() const { return Friends; }

	UFUNCTION(BlueprintPure, Category = "Friends")
	bool IsFriend(const FString& InAccountName) const;

	//~ Other people's wardrobe ---------------------------------------------

	/** Class of a friend (1 dominant .. 4 slave); 0 when unknown. */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	int32 GetFriendClass(const FString& InAccountName) const;

	/** May the local player equip / remove restraints on that account? */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	bool CanEditRestraintsOf(const FString& InAccountName) const;

	/** Resolves an account name from a character (display) name. */
	UFUNCTION(BlueprintPure, Category = "Friends")
	FString FindAccountByCharacterName(const FText& InCharacterName) const;

	/** GET /users/{account}/restraints into the "other" cache. */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void RefreshRestraintsFor(const FString& InAccountName);

	/** Account whose wardrobe is currently cached (empty = own). */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	FString GetViewedAccount() const { return ViewedAccount; }
	bool HasViewedRestraintsFor(const FString& Target) const
	{
		return bHasViewedRestraints && ViewedAccount.Equals(Target, ESearchCase::IgnoreCase);
	}

	/** Item worn by that account in a slot, from the cached response. */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	FString GetViewedRestraint(int32 Slot) const;

	/** Lock state of that account's slot, from the cached response. */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	FMyBondageLifeRestraintLock GetViewedLock(int32 Slot) const;

	/** Current gear of that account's worn restraint in a slot; default 1. */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	int32 GetViewedRestraintGear(int32 Slot) const;

	/** Current remote audience of that account's worn restraint in a slot; default 1. */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	int32 GetViewedRestraintAllowGroup(int32 Slot) const;

	/** Whether that account's worn restraint in a slot is powered on; default true. */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	bool GetViewedRestraintIsOn(int32 Slot) const;

	/** GET /users/{account}/restraints for the remote panel (multiple accounts allowed). */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void RefreshRemoteRestraintsFor(const TArray<FString>& InAccountNames);

	/** Last remote-panel snapshot for an account (copy). */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	TArray<FMyBondageLifeRemoteRestraintEntry> GetRemoteRestraintsFor(const FString& InAccountName) const;

	bool HasRemoteRestraintsFor(const FString& InAccountName) const;

	/** Remote W_Ele shock: announce "xxx使用yyy电了zzz一下。" to the whole room. */
	void AnnounceRestraintShock(const FString& TargetAccount, const FString& ItemId, const FString& TargetDisplayName);

	/** Writes into another account's wardrobe (PUT /users/{account}/restraints/{slot}). */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void EquipRestraintFor(const FString& InAccountName, int32 Slot, const FString& ItemId);

	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void UnequipRestraintFor(const FString& InAccountName, int32 Slot);

	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void LockRestraintFor(const FString& InAccountName, int32 Slot, int32 LockType, int32 DurationSeconds, const FString& Password);

	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void UnlockRestraintFor(const FString& InAccountName, int32 Slot, const FString& Password);

	/** Writes a restraint gear (PUT /users/{account}/restraints/{slot}/gear); empty Owner = self. */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void SetRestraintGearFor(const FString& InAccountName, int32 Slot, int32 Gear, const FString& TargetDisplayName = FString());

	/** PUT /users/{account}/restraints/{slot}/allow-group */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void SetRestraintAllowGroupFor(const FString& InAccountName, int32 Slot, int32 AllowGroup);

	/** PUT /users/{account}/restraints/{slot}/power; empty Owner = self. */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void SetRestraintPowerFor(const FString& InAccountName, int32 Slot, bool bIsOn, const FString& TargetDisplayName = FString());

	/** Updates the cached entry and broadcasts the change. */
	UFUNCTION(BlueprintCallable, Category = "Friends")
	void AddFriend(const FMyBondageLifeFriendEntry& Entry);

	/** Sets the online flag of a cached entry (used by presence fallbacks). */
	UFUNCTION(BlueprintCallable, Category = "Friends")
	void SetFriendOnline(const FString& InAccountName, bool bInOnline);

	/** GET /friends */
	UFUNCTION(BlueprintCallable, Category = "Friends")
	void RefreshFriendsFromServer();
	void FetchFriends(TFunction<void(bool)> OnDone);

	/** POST /friends/requests */
	UFUNCTION(BlueprintCallable, Category = "Friends")
	void RequestAddFriend(const FString& TargetAccount);

	/** POST /friends/requests/{id}/respond */
	UFUNCTION(BlueprintCallable, Category = "Friends")
	void RespondToFriendRequest(const FString& RequestId, bool bAccept, const FString& RequesterCharacterName);

	/** DELETE /friends/{account} */
	UFUNCTION(BlueprintCallable, Category = "Friends")
	void RemoveFriendOnServer(const FString& TargetAccount);

	/** GET /friends/requests?direction=incoming&status=pending */
	UFUNCTION(BlueprintCallable, Category = "Friends")
	void PollFriendRequests();

	/** POST /presence/heartbeat */
	UFUNCTION(BlueprintCallable, Category = "Friends")
	void SendPresenceHeartbeat();

	/** POST /presence/offline - marks this account offline right away. */
	UFUNCTION(BlueprintCallable, Category = "Friends")
	void SendPresenceOffline();

	//~ Contracts ---------------------------------------------------------

	/** GET /contracts/me */
	UFUNCTION(BlueprintCallable, Category = "Contract")
	void RefreshContractState();

	/** POST /contracts/requests (kind=formal needs a matured trial). */
	UFUNCTION(BlueprintCallable, Category = "Contract")
	void RequestContract(const FString& TargetAccount, bool bFormal);

	/** POST /contracts/requests/{id}/respond */
	UFUNCTION(BlueprintCallable, Category = "Contract")
	void RespondToContractRequest(const FString& RequestId, bool bAccept);

	/** DELETE /contracts/{id} */
	UFUNCTION(BlueprintCallable, Category = "Contract")
	void DissolveContract(const FString& ContractId);

	/** GET /contracts/requests?direction=incoming&status=pending */
	UFUNCTION(BlueprintCallable, Category = "Contract")
	void PollContractRequests();

	/** Contract with a specific account, as seen from this player. */
	UFUNCTION(BlueprintPure, Category = "Contract")
	EMyBondageLifeContractRole GetContractRoleWith(const FString& InAccountName) const;

	/** Looks up the cached friend entry of an account. */
	UFUNCTION(BlueprintPure, Category = "Friends")
	bool GetFriendEntry(const FString& InAccountName, FMyBondageLifeFriendEntry& OutEntry) const;

	/** Remembers that an account already has a master (known after a failed request). */
	void MarkAccountOwned(const FString& InAccountName);

	UFUNCTION(BlueprintPure, Category = "Contract")
	bool IsAccountKnownOwned(const FString& InAccountName) const;

	/** GET /users/{account}: public profile, including who owns this character. */
	UFUNCTION(BlueprintCallable, Category = "Contract")
	void RequestUserProfile(const FString& InAccountName);
	void FetchUserProfile(const FString& InAccountName, TFunction<void(const FMyBondageLifeUserProfile*)> OnDone);

	/** Cached public profile; false when it was never fetched. */
	UFUNCTION(BlueprintPure, Category = "Contract")
	bool GetUserProfile(const FString& InAccountName, FMyBondageLifeUserProfile& OutProfile) const;

	UPROPERTY(BlueprintAssignable, Category = "Contract")
	FMyBondageLifeUserProfileUpdated OnUserProfileUpdated;

	/** My master, if any. */
	UFUNCTION(BlueprintPure, Category = "Contract")
	FMyBondageLifeContractInfo GetContractAsSlave() const { return ContractAsSlave; }

	UFUNCTION(BlueprintPure, Category = "Contract")
	bool HasMaster() const { return bHasMaster; }

	/** Contracts where this player is the master. */
	UFUNCTION(BlueprintPure, Category = "Contract")
	TArray<FMyBondageLifeContractInfo> GetContractsAsMaster() const { return ContractsAsMaster; }

	UPROPERTY(BlueprintAssignable, Category = "Contract")
	FMyBondageLifeContractsChanged OnContractsChanged;

	UPROPERTY(BlueprintAssignable, Category = "Contract")
	FMyBondageLifeContractRequestReceived OnContractRequestReceived;

	UPROPERTY(BlueprintAssignable, Category = "Contract")
	FMyBondageLifeContractActionResult OnContractActionFinished;

	UPROPERTY(BlueprintAssignable, Category = "Friends")
	FMyBondageLifeFriendsChanged OnFriendsChanged;

	UPROPERTY(BlueprintAssignable, Category = "Friends")
	FMyBondageLifeFriendRequestReceived OnFriendRequestReceived;

	UPROPERTY(BlueprintAssignable, Category = "Friends")
	FMyBondageLifeFriendAnswerEvent OnFriendRequestAnswered;

	UPROPERTY(BlueprintAssignable, Category = "Friends")
	FMyBondageLifeFriendRequestSent OnFriendRequestSent;

	UPROPERTY(BlueprintAssignable, Category = "Account")
	FMyBondageLifeAuthSucceeded OnAuthSucceeded;

	UPROPERTY(BlueprintAssignable, Category = "Account")
	FMyBondageLifeAuthFailed OnAuthFailed;

	UPROPERTY(BlueprintAssignable, Category = "Account")
	FMyBondageLifeAuthFailed OnAuthVersionMismatch;

private:

	/** Fires a POST to /auth/<Path> with the given JSON body. */
	void SendAuthRequest(const FString& Path, const TSharedRef<class FJsonObject>& Payload, bool bIsRegistration);

	void HandleAuthResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully, bool bIsRegistration);

	/** Reads token/user out of a successful response. */
	bool ApplyAuthPayload(const TSharedPtr<class FJsonObject>& Payload);

	void FailAuth(const FText& Message);

	/** Turns a backend error payload into a player-facing message. */
	static FText MakeErrorText(int32 StatusCode, const FString& ErrorCode, const FString& ServerMessage, bool bIsRegistration);

	/** Polls requests / friends / presence while signed in. */
	void StartFriendPolling();
	void StopFriendPolling();

	/** Authenticated JSON call; OnDone receives the parsed body on success. */
	friend class UMyBondageLifePatreonWidget;

	int64 SupporterCoinBalance = 0;
	TMap<FString, TPair<int64, FString>> ShopOffers;
	bool bShopCatalogLoading = false;
	bool bSupportsTicketPriceConfirmation = false;
	void ApplyShopBalances(const TSharedPtr<FJsonObject>& Json);
	void HandleWardrobeOwnershipRejected(bool bOutfit, const FString& Owner, int32 Status,
		const TSharedPtr<FJsonObject>& Json);
	TMap<FString, TSet<FString>> TargetOwnedOutfits;
	TMap<FString, uint64> PendingTargetOwnership;
	uint64 TargetOwnershipSequence = 0;
	TMap<int32, TArray<FName>> OutfitPresetItemIds;
	/** 保存衣物预设前等待本地染色请求全部写回服务端，避免快照缺少刚改的颜色。 */
	void WhenOutfitColorWritesSettled(TFunction<void()> Next);
	void FinishOutfitColorWrite();
	int32 PendingOutfitColorWrites = 0;
	TArray<TFunction<void()>> AfterOutfitColorWrites;

	void SendFriendApiRequest(
		const FString& Verb,
		const FString& Path,
		const TSharedPtr<class FJsonObject>& Body,
		TFunction<void(bool bOk, int32 StatusCode, const TSharedPtr<class FJsonObject>& Json)>&& OnDone);

	FMyBondageLifeRemoteRestraintEntry* FindRemoteRestraintEntry(const FString& InAccountName, int32 Slot);
	void RefreshRemoteEntryControlFlag(FMyBondageLifeRemoteRestraintEntry& Entry);
	void AnnounceGearChange(const FString& TargetAccount, const FString& ItemId, int32 NewGear, const FString& TargetDisplayName);
	void AnnouncePowerChange(const FString& TargetAccount, const FString& ItemId, bool bIsOn, const FString& TargetDisplayName);

	using FBodyRequestCallback = TFunction<void(bool, int32, const TSharedPtr<FJsonObject>&)>;
	struct FQueuedBodyRequest
	{
		FString Verb;
		FString Path;
		TSharedPtr<FJsonObject> Payload;
		FBodyRequestCallback OnDone;
	};

	void QueueBodyRequest(const FString& Verb, const FString& Path, const TSharedPtr<FJsonObject>& Payload,
		FBodyRequestCallback OnDone);
	void SendNextBodyRequest();
	uint64 OwnOutfitSnapshotRevision = 0;
	bool ApplyOutfitPresetResponse(const FJsonObject& Outfit);
	void ApplyBodyPresetProfile(const FMyBondageLifeBodyProfile& Profile);
	TArray<FQueuedBodyRequest> BodyRequests;
	TSet<FString> UnsavedBodyFields;
	bool bBodyRequestInFlight = false;

	bool bLoggedIn = false;
	bool bAuthInFlight = false;
	uint64 AccountSessionGeneration = 0;

	FString AccountName;
	FString AccountId;
	FString CharacterName;
	int32 CharacterClass = 1;
	/** 账号数字 UID（用于房间名单比对）。 */
	FString OwnUid;
	FString Token;

	/** 账号数字 UID（用于房间名单比对）。 */

	const FString& GetUid() const { return OwnUid; }
	FDateTime CreatedAt;

	/** Body height multiplier (0.9 / 1.0 / 1.1). */
	float HeightScale = 1.0f;

	/** Hair style ID from DT_Hair (1 based). */
	int32 HairIndex = 1;
	int32 MakeupIndex = 1;
	int32 EyeIndex = 1;
	int32 BreastIndex = 1;
	int32 WaistIndex = 1;
	int32 ThighIndex = 1;
	int32 ButtIndex = 1;
	int32 ShoulderIndex = 0;
	int32 IdlePose = 0;
	int32 WalkPose = 0;
	int32 OrgasmControl = 1;
	bool bKneelForced = false;
	FString KneelForcedBy;
	bool bAllowAllBondage = false;
	int32 SkinColorIndex = 1;
	int32 LastBgmId = 1;

	int32 SkinId = 1;

	FString Difficulty = TEXT("normal");
	bool bCanChangeDifficulty = true;
	int32 DifficultyCooldownSeconds = 0;
	int32 SafewordCooldownSeconds = 0;
	double SafewordCooldownEndSeconds = 0.0;

	/** Slot -> item id of the equipped restraints. */
	TMap<int32, FString> EquippedRestraints;

	/** Slot -> active lock (absent when the slot is unlocked). */
	TMap<int32, FMyBondageLifeRestraintLock> RestraintLocks;

	/** Slot -> current gear (1..3). */
	TMap<int32, int32> EquippedRestraintGears;

	/** Slot -> remote audience (1..4). */
	TMap<int32, int32> EquippedRestraintAllowGroups;

	/** Slot -> powered state (absent = on). */
	TMap<int32, bool> EquippedRestraintOnStates;

	TArray<FString> PendingPersonalSystemMessages;
	FString ViewedAccount;
	uint64 ViewedRestraintsRequest = 0;
	uint64 ViewedRestraintsAppliedRequest = 0;
	bool bHasViewedRestraints = false;
	TMap<int32, FString> ViewedRestraints;
	TMap<int32, FMyBondageLifeRestraintLock> ViewedLocks;
	TMap<int32, int32> ViewedRestraintGears;
	TMap<int32, int32> ViewedRestraintAllowGroups;
	TMap<int32, bool> ViewedRestraintOnStates;

	/** Remote panel: account -> worn restraints snapshot (with server-computed remote flags). */
	TMap<FString, TArray<FMyBondageLifeRemoteRestraintEntry>> RemoteRestraints;
	TMap<FString, uint64> RemoteRestraintsRequests;
	TMap<FString, uint64> RemoteRestraintsAppliedRequest;
	TSet<FString> RemoteRestraintsInFlight;

	/** Friend list, refreshed from GET /friends. */
	TArray<FMyBondageLifeFriendEntry> Friends;

	/** Public profiles fetched through GET /users/{account}. */
	TMap<FString, FMyBondageLifeUserProfile> UserProfiles;

	/** When each profile was fetched (FPlatformTime seconds), for cache expiry. */
	TMap<FString, double> UserProfileFetchSeconds;

	/** Pending requests already surfaced to the UI. */
	TArray<FString> SeenRequestIds;

	/** My master, if any (GET /contracts/me -> asSlave). */
	FMyBondageLifeContractInfo ContractAsSlave;
	bool bHasMaster = false;

	/** Contracts where I am the master. */
	TArray<FMyBondageLifeContractInfo> ContractsAsMaster;

	/** Contract requests already surfaced to the UI. */
	TArray<FString> SeenContractRequestIds;

	/** Accounts reported as already owned by the service (TARGET_ALREADY_OWNED). */
	TArray<FString> KnownOwnedAccounts;

	FTSTicker::FDelegateHandle FriendPollHandle;
	double LastRequestPollSeconds = 0.0;
	double LastFriendsRefreshSeconds = 0.0;
	double LastHeartbeatSeconds = 0.0;
	double LastContractRefreshSeconds = 0.0;

public:

	// ---------------------------------------------------------------- outfits
	UFUNCTION(BlueprintCallable, Category = "Outfit")
	void RefreshOutfits(const FString& InAccount);

	UFUNCTION(BlueprintCallable, Category = "Outfit")
	void RefreshOutfitsForAccount(const FString& InAccount);

	UFUNCTION(BlueprintPure, Category = "Outfit")
	TMap<int32, FString> GetOutfitsForAccount(const FString& InAccount) const;

	UFUNCTION(BlueprintCallable, Category = "Outfit")
	void EquipOutfit(int32 Slot, const FString& ItemId);

	UFUNCTION(BlueprintCallable, Category = "Outfit")
	void UnequipOutfit(int32 Slot);

	UFUNCTION(BlueprintCallable, Category = "Outfit")
	void EquipOutfitFor(const FString& Owner, int32 Slot, const FString& ItemId);

	UFUNCTION(BlueprintCallable, Category = "Outfit")
	void UnequipOutfitFor(const FString& Owner, int32 Slot);

	UFUNCTION(BlueprintPure, Category = "Outfit")
	TMap<int32, FString> GetEquippedOutfits() const { return EquippedOutfits; }

	UFUNCTION(BlueprintCallable, Category = "Outfit")
	void SetOutfitColor(int32 Slot, int32 Channel, const FString& HexColor, const FString& Owner = FString());

	/** 槽位 -> 通道(1..3) -> #RRGGBB */
	UFUNCTION(BlueprintPure, Category = "Outfit")
	TMap<int32, FString> GetOutfitColors(int32 Slot) const;

	TMap<int32, TMap<int32, FString>> GetOutfitColorsForAccount(const FString& InAccount) const;

	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void SetRestraintColor(int32 Slot, int32 Channel, const FString& HexColor, const FString& Owner = FString());

	/** 脱下时清掉本地颜色缓存。 */
	void ClearRestraintColors(int32 Slot) { OwnRestraintColors.Remove(Slot); }
	void ClearOutfitColors(int32 Slot) { OwnOutfitColors.Remove(Slot); }

	UFUNCTION(BlueprintPure, Category = "Restraint")
	TMap<int32, FString> GetRestraintColors(int32 Slot) const;

	TMap<int32, TMap<int32, FString>> OwnRestraintColors;

	UFUNCTION(BlueprintPure, Category = "Outfit")
	TMap<int32, FString> GetViewedOutfits() const { return ViewedOutfits; }

	UPROPERTY(BlueprintAssignable, Category = "Outfit")
	FMyBondageLifeOutfitsChanged OnOutfitsChanged;

	UPROPERTY(BlueprintAssignable, Category = "Outfit")
	FMyBondageLifeAccountOutfitsChanged OnAccountOutfitsChanged;

	// ---------------------------------------------------------------- hand item
	UFUNCTION(BlueprintCallable, Category = "HandItem")
	void RefreshHandItem(const FString& InAccount = FString());

	UFUNCTION(BlueprintPure, Category = "HandItem")
	FString GetHandItem() const { return EquippedHandItem; }

	UFUNCTION(BlueprintPure, Category = "HandItem")
	FString GetHandItemForAccount(const FString& InAccount) const;

	UFUNCTION(BlueprintPure, Category = "HandItem")
	FString GetViewedHandItem() const { return ViewedHandItem; }

	UFUNCTION(BlueprintCallable, Category = "HandItem")
	void EquipHandItem(const FString& ItemId);

	UFUNCTION(BlueprintCallable, Category = "HandItem")
	void UnequipHandItem();

	/** True when any equipped restraint (regardless of isOn) binds the arms. */
	UFUNCTION(BlueprintPure, Category = "HandItem")
	bool HasEquippedArmRestraint() const;

	UPROPERTY(BlueprintAssignable, Category = "HandItem")
	FMyBondageLifeHandItemChanged OnHandItemChanged;

	UPROPERTY(BlueprintAssignable, Category = "HandItem")
	FMyBondageLifeAccountHandItemChanged OnAccountHandItemChanged;
	// ---------------------------------------------------------------- notifications
	UFUNCTION(BlueprintCallable, Category = "Notification")
	void RefreshNotifications();

	void RefreshRomanceNotifications();

	UFUNCTION(BlueprintCallable, Category = "Notification")
	void ResolveNotification(const FString& Id, bool bAccept);

	UFUNCTION(BlueprintPure, Category = "Notification")
	TArray<FMyBondageLifeNotification> GetNotifications() const { return PendingNotifications; }

	UFUNCTION(BlueprintPure, Category = "Notification")
	int32 GetPendingNotificationCount() const { return PendingNotifications.Num(); }

	UPROPERTY(BlueprintAssignable, Category = "Notification")
	FMyBondageLifeNotificationsChanged OnNotificationsChanged;

	UPROPERTY(BlueprintAssignable, Category = "Notification")
	FMyBondageLifeNotificationAdded OnNotificationAdded;

protected:

	UPROPERTY(Transient)
	TArray<FMyBondageLifeNotification> PendingNotifications;

	TSet<FString> NotifiedNotificationIds;
	/** 已点击同意/拒绝、等服务器处理完的请求，刷新时先过滤掉，避免同一个请求重新出现。 */
	TSet<FString> ResolvingNotificationIds;
	/** 最近一次从通知中心处理的请求发起者角色名（用于操作提示）。 */
	FString LastNotificationCharacterName;
public:
	FString GetLastNotificationCharacterName() const { return LastNotificationCharacterName; }
protected:

	UPROPERTY(Transient)
	TMap<int32, FString> EquippedOutfits;

	UPROPERTY(Transient)
	TMap<int32, FString> ViewedOutfits;

	TMap<int32, TMap<int32, FString>> OwnOutfitColors;
	TMap<FString, TMap<int32, TMap<int32, FString>>> OtherOutfitColors;

	TMap<FString, TMap<int32, FString>> OtherOutfits;

	UPROPERTY(Transient)
	FString EquippedHandItem;

	FString ViewedHandItem;
	TMap<FString, FString> OtherHandItems;

	void MergeNotifications(const TArray<FMyBondageLifeNotification>& Fetched, bool bFriendKind);

public:};
