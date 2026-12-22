// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyBondageLifeAccountSubsystem.h"

#include "Dom/JsonObject.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "MyBondageLife.h"
#include "MyBondageLifeServerConfig.h"
#include "Core/MyBondageLifeRestraintCatalog.h"
#include "Core/MyBondageLifeOutfitCatalog.h"
#include "Core/MyBondageLifeHandItemCatalog.h"
#include "Core/MyBondageLifeClientVersion.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include "MyBondageLifeCharacter.h"
#include "MyBondageLifePlayerController.h"
#include "GameFramework/PlayerController.h"
#include "Network/MyBondageLifeSessionSubsystem.h"

namespace
{
	void ParseOutfitColors(const TSharedPtr<FJsonObject>& Item, TMap<int32, FString>& OutColors);
}

namespace
{
	/** Maps the service role string to the enum used by the UI. */
	EMyBondageLifeContractRole ParseContractRole(const FString& RoleText)
	{
		if (RoleText == TEXT("temporary_master")) { return EMyBondageLifeContractRole::TemporaryMaster; }
		if (RoleText == TEXT("temporary_slave")) { return EMyBondageLifeContractRole::TemporarySlave; }
		if (RoleText == TEXT("master")) { return EMyBondageLifeContractRole::Master; }
		if (RoleText == TEXT("slave")) { return EMyBondageLifeContractRole::Slave; }
		return EMyBondageLifeContractRole::None;
	}

	/** Reads an ISO-8601 timestamp field; a null time when absent. */
	FDateTime ParseIsoField(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		FString Text;
		FDateTime Value;
		if (Object.IsValid() && Object->TryGetStringField(Field, Text) && FDateTime::ParseIso8601(*Text, Value))
		{
			return Value;
		}
		return FDateTime();
	}

	/** Reads one entry of /contracts/me (asSlave object or one asMaster item). */
	FMyBondageLifeContractInfo ParseContractEntry(const TSharedPtr<FJsonObject>& Object, bool bAsMaster)
	{
		FMyBondageLifeContractInfo Info;
		if (!Object.IsValid())
		{
			return Info;
		}

		Object->TryGetStringField(TEXT("contractId"), Info.ContractId);

		FString StatusText;
		Object->TryGetStringField(TEXT("status"), StatusText);
		const bool bFormal = StatusText == TEXT("formal");

		const TSharedPtr<FJsonObject>* PeerObject = nullptr;
		if (Object->TryGetObjectField(bAsMaster ? TEXT("slave") : TEXT("master"), PeerObject) && PeerObject && PeerObject->IsValid())
		{
			(*PeerObject)->TryGetStringField(TEXT("account"), Info.PeerAccount);
			(*PeerObject)->TryGetStringField(TEXT("characterName"), Info.PeerCharacterName);

			double ClassValue = 1.0;
			if ((*PeerObject)->TryGetNumberField(TEXT("characterClass"), ClassValue))
			{
				Info.PeerClass = FMath::Clamp(static_cast<int32>(ClassValue), 1, 4);
			}
		}

		Info.Role = bFormal
			? (bAsMaster ? EMyBondageLifeContractRole::Master : EMyBondageLifeContractRole::Slave)
			: (bAsMaster ? EMyBondageLifeContractRole::TemporaryMaster : EMyBondageLifeContractRole::TemporarySlave);

		const FDateTime TrialStartedAt = ParseIsoField(Object, TEXT("trialStartedAt"));
		const FDateTime FormalStartedAt = ParseIsoField(Object, TEXT("formalStartedAt"));
		Info.Since = bFormal ? FormalStartedAt : TrialStartedAt;
		Info.TrialEndsAt = ParseIsoField(Object, TEXT("trialEndsAt"));

		return Info;
	}

	/** Extracts the error code of a failed backend call. */
	FString ContractErrorCode(const TSharedPtr<FJsonObject>& Json)
	{
		FString Code;
		if (Json.IsValid())
		{
			const TSharedPtr<FJsonObject>* ErrorObject = nullptr;
			if (Json->TryGetObjectField(TEXT("error"), ErrorObject) && ErrorObject && ErrorObject->IsValid())
			{
				(*ErrorObject)->TryGetStringField(TEXT("code"), Code);
			}
		}
		return Code;
	}
	/** Request timeout; a slower answer is reported as "server not responding". */
	constexpr float AuthRequestTimeoutSeconds = 8.0f;
}

FString UMyBondageLifeAccountSubsystem::GetServerUrl()
{
	// Endpoint comes from Config/ServerConfig.ini, never hard coded.
	return FMyBondageLifeServerConfig::GetBaseUrl();
}

void UMyBondageLifeAccountSubsystem::RequestLogin(const FString& Account, const FString& Password)
{
	if (bAuthInFlight)
	{
		return;
	}

	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("account"), Account);
	Payload->SetStringField(TEXT("password"), Password);

	SendAuthRequest(TEXT("login"), Payload, false);
}

void UMyBondageLifeAccountSubsystem::RequestRegister(const FString& Account, const FString& Password, const FString& InCharacterName, int32 InCharacterClass)
{
	if (bAuthInFlight)
	{
		return;
	}

	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("account"), Account);
	Payload->SetStringField(TEXT("password"), Password);
	Payload->SetStringField(TEXT("characterName"), InCharacterName);
	Payload->SetNumberField(TEXT("characterClass"), InCharacterClass);

	SendAuthRequest(TEXT("register"), Payload, true);
}

void UMyBondageLifeAccountSubsystem::SendAuthRequest(const FString& Path, const TSharedRef<FJsonObject>& Payload, bool bIsRegistration)
{
	FString Body;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Body);
	FJsonSerializer::Serialize(Payload, Writer);

	const FString Url = FString::Printf(TEXT("%s/auth/%s"), *GetServerUrl(), *Path);

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetHeader(TEXT("ngrok-skip-browser-warning"), TEXT("1"));
	Request->SetURL(Url);
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetHeader(TEXT("Accept"), TEXT("application/json"));
	Request->SetHeader(TEXT("X-Client-Version"), MyBondageLifeClientVersion::Number);
	Request->SetContentAsString(Body);
	Request->SetTimeout(AuthRequestTimeoutSeconds);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	Request->OnProcessRequestComplete().BindLambda(
		[WeakThis, bIsRegistration](FHttpRequestPtr HttpRequest, FHttpResponsePtr HttpResponse, bool bConnectedSuccessfully)
		{
			if (UMyBondageLifeAccountSubsystem* Self = WeakThis.Get())
			{
				Self->HandleAuthResponse(HttpRequest, HttpResponse, bConnectedSuccessfully, bIsRegistration);
			}
		});

	bAuthInFlight = true;

	UE_LOG(LogMyBondageLife, Log, TEXT("Account: POST %s (%s)"), *Url, bIsRegistration ? TEXT("register") : TEXT("login"));

	if (!Request->ProcessRequest())
	{
		bAuthInFlight = false;
		FailAuth(FText::FromString(TEXT("\u65E0\u6CD5\u53D1\u9001\u8BF7\u6C42\uFF0C\u8BF7\u68C0\u67E5\u7F51\u7EDC")));
	}
}

void UMyBondageLifeAccountSubsystem::HandleAuthResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully, bool bIsRegistration)
{
	bAuthInFlight = false;

	if (!bConnectedSuccessfully || !Response.IsValid())
	{
		// "服务器无响应"
		FailAuth(FText::FromString(TEXT("\u670D\u52A1\u5668\u65E0\u54CD\u5E94\uFF0C\u8BF7\u786E\u8BA4\u670D\u52A1\u5668\u5DF2\u542F\u52A8\u6216\u7A0D\u540E\u91CD\u8BD5")));
		return;
	}

	const int32 StatusCode = Response->GetResponseCode();
	const FString Body = Response->GetContentAsString();

	if (StatusCode >= 200 && StatusCode < 300)
	{
		TSharedPtr<FJsonObject> Json;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
		if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid() || !ApplyAuthPayload(Json))
		{
			FailAuth(FText::FromString(TEXT("\u670D\u52A1\u5668\u8FD4\u56DE\u7684\u6570\u636E\u65E0\u6CD5\u89E3\u6790")));
			return;
		}

		UE_LOG(LogMyBondageLife, Log, TEXT("Account: %s succeeded for '%s' (character '%s', class %d)"),
			bIsRegistration ? TEXT("registration") : TEXT("login"), *AccountName, *CharacterName, CharacterClass);

		OnAuthSucceeded.Broadcast();
		return;
	}

	// Error payload: { "error": { "code": "...", "message": "..." } }
	FString ErrorCode;
	FString ServerMessage;
	TSharedPtr<FJsonObject> Json;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
	if (FJsonSerializer::Deserialize(Reader, Json) && Json.IsValid())
	{
		const TSharedPtr<FJsonObject>* ErrorObject = nullptr;
		if (Json->TryGetObjectField(TEXT("error"), ErrorObject) && ErrorObject && ErrorObject->IsValid())
		{
			(*ErrorObject)->TryGetStringField(TEXT("code"), ErrorCode);
			(*ErrorObject)->TryGetStringField(TEXT("message"), ServerMessage);
		}
	}

	UE_LOG(LogMyBondageLife, Warning, TEXT("Account: request failed (%d) code='%s' message='%s'"),
		StatusCode, *ErrorCode, *ServerMessage);

	if (StatusCode == 426 || ErrorCode == TEXT("CLIENT_VERSION_MISMATCH"))
	{
		const FText Message = NSLOCTEXT("Authentication", "ClientVersionMismatch", "当前客户端版本过期，请更新客户端");
		FailAuth(Message);
		OnAuthVersionMismatch.Broadcast(Message);
		return;
	}
	FailAuth(MakeErrorText(StatusCode, ErrorCode, ServerMessage, bIsRegistration));
}

bool UMyBondageLifeAccountSubsystem::ApplyAuthPayload(const TSharedPtr<FJsonObject>& Payload)
{
	if (!Payload->TryGetStringField(TEXT("token"), Token) || Token.IsEmpty())
	{
		return false;
	}

	const TSharedPtr<FJsonObject>* UserObject = nullptr;
	if (!Payload->TryGetObjectField(TEXT("user"), UserObject) || !UserObject || !UserObject->IsValid())
	{
		return false;
	}

	(*UserObject)->TryGetStringField(TEXT("id"), AccountId);

	// 顶层 uid 优先；兼容 user.uid 及数字/字符串类型。
	OwnUid.Reset();
	{
		auto ReadUid = [](const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, FString& Out)
		{
			if (!Obj.IsValid()) { return; }
			FString AsString;
			if (Obj->TryGetStringField(Field, AsString)) { Out = AsString; return; }
			double AsNumber = 0.0;
			if (Obj->TryGetNumberField(Field, AsNumber)) { Out = FString::Printf(TEXT("%lld"), static_cast<int64>(AsNumber)); }
		};
		ReadUid(Payload, TEXT("uid"), OwnUid);
		if (OwnUid.IsEmpty()) { ReadUid(*UserObject, TEXT("uid"), OwnUid); }
	}
	(*UserObject)->TryGetStringField(TEXT("account"), AccountName);
	(*UserObject)->TryGetStringField(TEXT("characterName"), CharacterName);

	{
		double MakeupValue = 1.0;
		if ((*UserObject)->TryGetNumberField(TEXT("makeupIndex"), MakeupValue))
		{
			MakeupIndex = FMath::Clamp(static_cast<int32>(MakeupValue), 1, 64);
		}
		else if (Payload->TryGetNumberField(TEXT("makeupIndex"), MakeupValue))
		{
			MakeupIndex = FMath::Clamp(static_cast<int32>(MakeupValue), 1, 64);
		}

		double EyeValue = 1.0;
		if ((*UserObject)->TryGetNumberField(TEXT("eyeIndex"), EyeValue) || Payload->TryGetNumberField(TEXT("eyeIndex"), EyeValue))
		{
			EyeIndex = FMath::Clamp(static_cast<int32>(EyeValue), 1, 64);
		}

		double BreastValue = 1.0;
		if ((*UserObject)->TryGetNumberField(TEXT("breastIndex"), BreastValue))
		{
			BreastIndex = FMath::Clamp(static_cast<int32>(BreastValue), 0, 3);
		}
		double WaistValue = 1.0;
		if ((*UserObject)->TryGetNumberField(TEXT("waistIndex"), WaistValue))
		{
			WaistIndex = FMath::Clamp(static_cast<int32>(WaistValue), 0, 2);
		}
		double SkinColorValue = 1.0;
		double BgmValue = 1.0;
		if ((*UserObject)->TryGetNumberField(TEXT("lastBgmId"), BgmValue))
		{
			LastBgmId = FMath::Clamp(static_cast<int32>(BgmValue), 1, 9999);
		}

		if ((*UserObject)->TryGetNumberField(TEXT("skinColorIndex"), SkinColorValue))
		{
			SkinColorIndex = FMath::Clamp(static_cast<int32>(SkinColorValue), 1, 64);
			UE_LOG(LogMyBondageLife, Log, TEXT("SkinColor: login index %d."), SkinColorIndex);
		}

		double ThighValue = 1.0;
		if ((*UserObject)->TryGetNumberField(TEXT("thighIndex"), ThighValue))
		{
			ThighIndex = FMath::Clamp(static_cast<int32>(ThighValue), 0, 2);
		}
		int32 SavedButtIndex = 1;
		(*UserObject)->TryGetNumberField(TEXT("buttIndex"), SavedButtIndex);
		ButtIndex = FMath::Clamp(SavedButtIndex, 0, 2);
		double ShoulderValue = 0.0;
		if ((*UserObject)->TryGetNumberField(TEXT("shoulderIndex"), ShoulderValue))
		{
			ShoulderIndex = FMath::Clamp(static_cast<int32>(ShoulderValue), 0, 1);
		}
	}
	double PoseValue = 0.0;
	if ((*UserObject)->TryGetNumberField(TEXT("idlePose"), PoseValue))
	{
		IdlePose = FMath::Clamp(static_cast<int32>(PoseValue), 0, 2);
	}
	if ((*UserObject)->TryGetNumberField(TEXT("walkPose"), PoseValue))
	{
		WalkPose = FMath::Clamp(static_cast<int32>(PoseValue), 0, 1);
	}
	if ((*UserObject)->TryGetNumberField(TEXT("orgasmControl"), PoseValue))
	{
		OrgasmControl = FMath::Clamp(static_cast<int32>(PoseValue), 0, 4);
	}
	(*UserObject)->TryGetBoolField(TEXT("kneelForced"), bKneelForced);
	(*UserObject)->TryGetStringField(TEXT("kneelForcedBy"), KneelForcedBy);
	bAllowAllBondage = false;
	(*UserObject)->TryGetBoolField(TEXT("allowAllBondage"), bAllowAllBondage);

	double ClassValue = 1.0;
	if ((*UserObject)->TryGetNumberField(TEXT("characterClass"), ClassValue))
	{
		CharacterClass = FMath::Clamp(static_cast<int32>(ClassValue), 1, 4);
	}

	// Body height multiplier: 0.9 / 1.0 / 1.1 (server keeps the whitelist).
	double HeightValue = 1.0;
	if ((*UserObject)->TryGetNumberField(TEXT("heightScale"), HeightValue))
	{
		HeightScale = FMath::Clamp(static_cast<float>(HeightValue), 0.5f, 2.0f);
	}

	// Hair style: the DT_Hair row ID, 1 based.
	double HairValue = 1.0;
	if ((*UserObject)->TryGetNumberField(TEXT("hairIndex"), HairValue))
	{
		HairIndex = FMath::Clamp(static_cast<int32>(HairValue), 1, 64);
	}

	// Difficulty: normal / extreme, plus the server-computed switch state.
	FString DifficultyText;
	if ((*UserObject)->TryGetStringField(TEXT("difficulty"), DifficultyText) && !DifficultyText.IsEmpty())
	{
		Difficulty = DifficultyText;
	}
	(*UserObject)->TryGetBoolField(TEXT("canChangeDifficulty"), bCanChangeDifficulty);
	double CooldownValue = 0.0;
	if ((*UserObject)->TryGetNumberField(TEXT("difficultyCooldownSeconds"), CooldownValue))
	{
		DifficultyCooldownSeconds = FMath::Max(0, static_cast<int32>(CooldownValue));
	}

	double SafewordCooldownValue = 0.0;
	if ((*UserObject)->TryGetNumberField(TEXT("safewordCooldownSeconds"), SafewordCooldownValue))
	{
		SafewordCooldownSeconds = FMath::Max(0, static_cast<int32>(SafewordCooldownValue));
		SafewordCooldownEndSeconds = FPlatformTime::Seconds() + SafewordCooldownSeconds;
	}

	// Skin: the DT_Skin row ID, 1 based.
	double SkinValue = 1.0;
	if ((*UserObject)->TryGetNumberField(TEXT("skinId"), SkinValue))
	{
		SkinId = FMath::Clamp(static_cast<int32>(SkinValue), 1, 64);
		OnSkinChanged.Broadcast(SkinId);
	}

	// e.g. "2026-10-26T10:39:29.323Z" - the account creation date shown in the
	// personal info panel.
	FString CreatedAtString;
	if ((*UserObject)->TryGetStringField(TEXT("createdAt"), CreatedAtString))
	{
		FDateTime ParsedCreatedAt;
		if (FDateTime::ParseIso8601(*CreatedAtString, ParsedCreatedAt))
		{
			CreatedAt = ParsedCreatedAt;
		}
		else
		{
			UE_LOG(LogMyBondageLife, Warning, TEXT("Account: could not parse createdAt '%s'."), *CreatedAtString);
		}
	}

	if (CharacterName.IsEmpty())
	{
		CharacterName = TEXT("\u89D2\u8272\u540D");
	}

	bLoggedIn = true;


	// Friends are served by the backend: start polling and load the list.

	StartFriendPolling();

	RefreshFriendsFromServer();

	RefreshContractState();
	RefreshRestraints();
	RefreshHandItem();
	RefreshShopOwnership();
	RefreshShopState();
	RefreshContractState();

	// 登录后立刻拉一次自己的公开资料：UID 用于规则（听觉白名单）与个人信息显示。
	if (!AccountName.IsEmpty())
	{
		RequestUserProfile(AccountName);
	}

	// Realtime channel: pushes from the service replace the polling fallback.
	ConnectRealtime();
	return true;
}

void UMyBondageLifeAccountSubsystem::FailAuth(const FText& Message)
{
	OnAuthFailed.Broadcast(Message);
}

void UMyBondageLifeAccountSubsystem::LogOut()
{
	UE_LOG(LogMyBondageLife, Log, TEXT("Account: signed out '%s'."), *AccountName);

	// Tell the service this account is going offline before the token is dropped.

	SendPresenceOffline();


	++AccountSessionGeneration;
	BodyRequests.Reset();
	UnsavedBodyFields.Reset();
	bBodyRequestInFlight = false;
	bLoggedIn = false;
	Token.Reset();
	DisconnectRealtime();
	StopFriendPolling();

	Friends.Reset();

	SeenRequestIds.Reset();
	AccountName.Reset();
	AccountId.Reset();
	OwnUid.Reset();
	CharacterName.Reset();
	CharacterClass = 1;
	CreatedAt = FDateTime();
	HeightScale = 1.0f;
	HairIndex = MakeupIndex = EyeIndex = BreastIndex = WaistIndex = ThighIndex = ButtIndex = 1;
	ShoulderIndex = IdlePose = WalkPose = 0;
	SkinId = SkinColorIndex = LastBgmId = OrgasmControl = 1;
	bKneelForced = false;
	KneelForcedBy.Reset();
	bAllowAllBondage = false;
	Difficulty = TEXT("normal");
	bCanChangeDifficulty = true;
	DifficultyCooldownSeconds = SafewordCooldownSeconds = 0;
	SafewordCooldownEndSeconds = 0.0;

	UserProfiles.Reset();
	UserProfileFetchSeconds.Reset();
	bHasMaster = false;
	ContractAsSlave = {};
	ContractsAsMaster.Reset();
	SeenContractRequestIds.Reset();
	KnownOwnedAccounts.Reset();
	OwnRomances.Reset();
	ViewedRomances.Reset();
	PendingNotifications.Reset();
	PendingPersonalSystemMessages.Reset();
	NotifiedNotificationIds.Reset();
	ResolvingNotificationIds.Reset();
	LastNotificationCharacterName.Reset();

	ViewedAccount.Reset();
	ViewedRulesAccount.Reset();
	++ViewedRuleRefreshRevision;
	++OwnRuleRefreshRevision;
	EnabledRules.Reset();
	RuleDetailJson.Reset();
	ViewedEnabledRules.Reset();
	ViewedRuleDetailJson.Reset();
	bHasMasterAccount = false;
	bRulesCanEdit = false;
	EquippedRestraints.Reset();
	EquippedRestraintGears.Reset();
	EquippedRestraintAllowGroups.Reset();
	EquippedRestraintOnStates.Reset();
	RestraintLocks.Reset();
	ViewedRestraints.Reset();
	ViewedLocks.Reset();
	ViewedRestraintGears.Reset();
	ViewedRestraintAllowGroups.Reset();
	ViewedRestraintOnStates.Reset();
	RemoteRestraints.Reset();
	RemoteRestraintsRequests.Reset();
	RemoteRestraintsAppliedRequest.Reset();
	RemoteRestraintsInFlight.Reset();
	OwnRestraintColors.Reset();
	EquippedOutfits.Reset();
	++OwnOutfitSnapshotRevision;
	ViewedOutfits.Reset();
	OwnOutfitColors.Reset();
	OtherOutfitColors.Reset();
	OtherOutfits.Reset();
	EquippedHandItem.Reset();
	ViewedHandItem.Reset();
	OtherHandItems.Reset();
	PendingOutfitColorWrites = 0;
	AfterOutfitColorWrites.Reset();
	Money = 0;
	SupporterCoinBalance = 0;
	ShopOffers.Reset();
	TargetOwnedOutfits.Reset();
	PendingTargetOwnership.Reset();
	OutfitPresetItemIds.Reset();
	bShopCatalogLoading = false;
	bSupportsTicketPriceConfirmation = false;
	OwnedRestraintIds.Reset();
	OwnedOutfitIds.Reset();

	bHasQuestMaster = false;
	QuestMasterAccount.Reset();
	QuestRemainSeconds = 0;
	DailyQuests.Reset();
	WeeklyQuest = {};
	SlaveQuestsAccount.Reset();
	SlaveDailyQuests.Reset();
	SlaveWeeklyQuest = {};

	FurnitureStates.Reset();
	FurnitureHostAccount.Reset();
	DoorStates.Reset();
	DoorHostAccount.Reset();
	TractionLeader.Reset();
	TractionFollowers.Reset();
	bTractionStartPending = false;
}

FString UMyBondageLifeAccountSubsystem::GetDefaultRoomName() const
{
	// "<角色名>的房间"; the account name is only a fallback before the
	// character identity is known.
	const FString RoomOwnerName = CharacterName.IsEmpty()
		? (AccountName.IsEmpty() ? FString(TEXT("Player")) : AccountName)
		: CharacterName;

	return FString::Printf(TEXT("%s\u7684\u623F\u95F4"), *RoomOwnerName);
}

FText UMyBondageLifeAccountSubsystem::MakeErrorText(int32 StatusCode, const FString& ErrorCode, const FString& ServerMessage, bool bIsRegistration)
{
	if (ErrorCode == TEXT("ACCOUNT_TAKEN"))
	{
		return FText::FromString(TEXT("\u8BE5\u8D26\u53F7\u5DF2\u88AB\u6CE8\u518C\uFF0C\u8BF7\u66F4\u6362\u8D26\u53F7ID"));
	}

	if (ErrorCode == TEXT("INVALID_CREDENTIALS"))
	{
		// The service deliberately does not say which half was wrong (anti-enumeration).
		return FText::FromString(TEXT("\u8D26\u53F7\u6216\u5BC6\u7801\u9519\u8BEF"));
	}

	if (ErrorCode == TEXT("VALIDATION_ERROR"))
	{
		if (ServerMessage.Contains(TEXT("password")))
		{
			return FText::FromString(TEXT("\u5BC6\u7801\u957F\u5EA6\u4E0D\u7B26\u5408\u670D\u52A1\u5668\u8981\u6C42\uFF08\u81F3\u5C11 8 \u4F4D\uFF09"));
		}
		if (ServerMessage.Contains(TEXT("account")))
		{
			return FText::FromString(TEXT("\u8D26\u53F7ID \u683C\u5F0F\u4E0D\u5BF9\uFF08\u5B57\u6BCD\u3001\u6570\u5B57\u6216\u4E0B\u5212\u7EBF\uFF09"));
		}
		if (ServerMessage.Contains(TEXT("characterName")))
		{
			return FText::FromString(TEXT("\u89D2\u8272\u540D\u4E0D\u5408\u6CD5\uFF08\u6700\u591A 8 \u4E2A\u5B57\u7B26\uFF09"));
		}
		if (ServerMessage.Contains(TEXT("characterClass")))
		{
			return FText::FromString(TEXT("\u89D2\u8272\u7C7B\u522B\u5FC5\u987B\u662F 1\u30012\u30013 \u6216 4"));
		}

		return FText::FromString(FString::Printf(TEXT("\u63D0\u4EA4\u7684\u6570\u636E\u4E0D\u5408\u6CD5\uFF1A%s"), *ServerMessage));
	}

	if (StatusCode == 401)
	{
		return FText::FromString(TEXT("\u8D26\u53F7\u6216\u5BC6\u7801\u9519\u8BEF"));
	}
	if (StatusCode == 409)
	{
		return FText::FromString(TEXT("\u8BE5\u8D26\u53F7\u5DF2\u88AB\u6CE8\u518C\uFF0C\u8BF7\u66F4\u6362\u8D26\u53F7ID"));
	}
	if (StatusCode == 404)
	{
		return FText::FromString(TEXT("\u670D\u52A1\u7AEF\u4E0D\u5B58\u5728\u8BE5\u63A5\u53E3\uFF0C\u8BF7\u786E\u8BA4\u670D\u52A1\u5668\u7248\u672C"));
	}
	if (StatusCode >= 500)
	{
		return FText::FromString(TEXT("\u670D\u52A1\u5668\u5185\u90E8\u9519\u8BEF\uFF0C\u8BF7\u7A0D\u540E\u91CD\u8BD5"));
	}

	if (!ServerMessage.IsEmpty())
	{
		return FText::FromString(FString::Printf(TEXT("%s\uFF08%s\uFF09"), *ServerMessage, *ErrorCode));
	}

	return FText::FromString(FString::Printf(
		TEXT("%s\u5931\u8D25\uFF08HTTP %d\uFF09"),
		bIsRegistration ? TEXT("\u6CE8\u518C") : TEXT("\u767B\u5F55"), StatusCode));
}

FString UMyBondageLifeAccountSubsystem::MakeCharacterClassLabel(int32 ClassValue)
{
	switch (ClassValue)
	{
	case 1: return TEXT("\u652F\u914D\u8005");   // 支配者
	case 2: return TEXT("\u8F6C\u6362\u8005");   // 转换者
	case 3: return TEXT("\u81E3\u670D\u8005");   // 臣服者
	case 4: return TEXT("\u5974\u96B6");         // 奴隶
	default: return TEXT("---");
	}
}

FString UMyBondageLifeAccountSubsystem::GetCharacterClassLabel() const
{
	switch (CharacterClass)
	{
	case 1: return TEXT("\u652F\u914D\u8005");   // 支配者
	case 2: return TEXT("\u8F6C\u6362\u8005");   // 转换者
	case 3: return TEXT("\u81E3\u670D\u8005");   // 臣服者
	case 4: return TEXT("\u5974\u96B6");         // 奴隶
	default: return TEXT("---");
	}
}

bool UMyBondageLifeAccountSubsystem::IsFriend(const FString& InAccountName) const
{
	return Friends.ContainsByPredicate([&InAccountName](const FMyBondageLifeFriendEntry& Entry)
	{
		return Entry.AccountName == InAccountName;
	});
}

void UMyBondageLifeAccountSubsystem::AddFriend(const FMyBondageLifeFriendEntry& Entry)
{
	if (Entry.AccountName.IsEmpty())
	{
		return;
	}

	if (FMyBondageLifeFriendEntry* Existing = Friends.FindByPredicate(
		[&Entry](const FMyBondageLifeFriendEntry& Candidate)
		{
			return Candidate.AccountName == Entry.AccountName;
		}))
	{
		*Existing = Entry;
	}
	else
	{
		Friends.Add(Entry);
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Friends: added '%s' (%s)."), *Entry.CharacterName, *Entry.AccountName);
	OnFriendsChanged.Broadcast();
}

void UMyBondageLifeAccountSubsystem::SetFriendOnline(const FString& InAccountName, bool bInOnline)
{
	FMyBondageLifeFriendEntry* Existing = Friends.FindByPredicate(
		[&InAccountName](const FMyBondageLifeFriendEntry& Candidate)
		{
			return Candidate.AccountName == InAccountName;
		});

	if (!Existing || Existing->bOnline == bInOnline)
	{
		return;
	}

	Existing->bOnline = bInOnline;
	OnFriendsChanged.Broadcast();
}

// ---------------------------------------------------------------------------
// Friends (REST: /friends, /friends/requests, /presence/heartbeat)
// ---------------------------------------------------------------------------

void UMyBondageLifeAccountSubsystem::SendFriendApiRequest(
	const FString& Verb,
	const FString& Path,
	const TSharedPtr<FJsonObject>& Body,
	TFunction<void(bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)>&& OnDone)
{
	if (!bLoggedIn || Token.IsEmpty())
	{
		if (OnDone)
		{
			OnDone(false, 0, nullptr);
		}
		return;
	}

	auto* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr;
	const bool bDedicatedStateRequest = Session && Session->IsDedicatedConnection()
		&& (Path.StartsWith(TEXT("/door/")) || Path.StartsWith(TEXT("/furniture/")));
	const bool bDedicatedRoomWrite = bDedicatedStateRequest && Verb == TEXT("POST");
	FString InstanceId;
	int32 RoomGeneration = 0;
	uint64 JoinSerial = 0;
	if (bDedicatedRoomWrite)
	{
		FString HostAccount;
		if (!Session->GetDedicatedWriteContext(InstanceId, RoomGeneration, JoinSerial)
			|| !Body || !Body->TryGetStringField(TEXT("hostAccount"), HostAccount)
			|| !HostAccount.Equals(Session->GetRoomHostAccount(), ESearchCase::IgnoreCase))
		{
			if (OnDone) { OnDone(false, 409, nullptr); }
			return;
		}
	}

	FString BodyString;
	if (Body.IsValid())
	{
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&BodyString);
		if (bDedicatedRoomWrite)
		{
			auto DedicatedBody = MakeShared<FJsonObject>(*Body);
			DedicatedBody->SetStringField(TEXT("mapName"), Session->GetDedicatedMapName());
			FJsonSerializer::Serialize(DedicatedBody, Writer);
		}
		else
		{
			FJsonSerializer::Serialize(Body.ToSharedRef(), Writer);
		}
	}

	FString Url = FString::Printf(TEXT("%s%s"), *GetServerUrl(), *Path);
	if (bDedicatedStateRequest && Verb == TEXT("GET"))
	{
		Url += Path.Contains(TEXT("?")) ? TEXT("&mapName=") : TEXT("?mapName=");
		Url += Session->GetDedicatedMapName();
	}

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetHeader(TEXT("ngrok-skip-browser-warning"), TEXT("1"));
	Request->SetURL(Url);
	Request->SetVerb(Verb);
	// Only announce a JSON body when one is actually sent: Fastify rejects a request
	// Fastify needs a JSON parser for every body-carrying verb: a DELETE without a
	// body is rejected (415), so verbs other than GET always send "{}".
	if (BodyString.IsEmpty() && !Verb.Equals(TEXT("GET"), ESearchCase::IgnoreCase))
	{
		BodyString = TEXT("{}");
	}

	if (!BodyString.IsEmpty())
	{
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetContentAsString(BodyString);
	}
	Request->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("Bearer %s"), *Token));
	if (bDedicatedRoomWrite)
	{
		Request->SetHeader(TEXT("x-dedicated-generation"), FString::FromInt(RoomGeneration));
		Request->SetHeader(TEXT("x-dedicated-instance-id"), InstanceId);
	}
	Request->SetTimeout(AuthRequestTimeoutSeconds);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	Request->OnProcessRequestComplete().BindLambda(
		[WeakThis, Generation = AccountSessionGeneration, Verb, Path, OnDone,
			WeakSession = TWeakObjectPtr(Session), bDedicatedRoomWrite, JoinSerial](
				FHttpRequestPtr, FHttpResponsePtr Response, bool bConnectedSuccessfully)
		{
			const UMyBondageLifeAccountSubsystem* Account = WeakThis.Get();
			if (!Account || Account->AccountSessionGeneration != Generation)
			{
				return;
			}

			auto* ActiveSession = WeakSession.Get();
			if (bDedicatedRoomWrite)
			{
				FString ActiveInstance;
				int32 ActiveGeneration = 0;
				uint64 ActiveSerial = 0;
				if (!ActiveSession || !ActiveSession->GetDedicatedWriteContext(ActiveInstance, ActiveGeneration, ActiveSerial)
					|| ActiveSerial != JoinSerial)
				{
					return;
				}
			}

			if (!bConnectedSuccessfully || !Response.IsValid())
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Friends: %s %s failed (no response)."), *Verb, *Path);
				if (OnDone)
				{
					OnDone(false, 0, nullptr);
				}
				return;
			}

			const int32 StatusCode = Response->GetResponseCode();
			const FString BodyText = Response->GetContentAsString();

			TSharedPtr<FJsonObject> Json;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(BodyText);
			if (!FJsonSerializer::Deserialize(Reader, Json))
			{
				Json = nullptr;
			}

			if (StatusCode >= 200 && StatusCode < 300)
			{
				UE_LOG(LogMyBondageLife, Log, TEXT("Friends: %s %s -> %d"), *Verb, *Path, StatusCode);
				if (OnDone)
				{
					OnDone(true, StatusCode, Json);
				}
				return;
			}

			FString ErrorCode;
			FString ErrorMessage;
			if (Json.IsValid())
			{
				const TSharedPtr<FJsonObject>* ErrorObject = nullptr;
				if (Json->TryGetObjectField(TEXT("error"), ErrorObject) && ErrorObject && ErrorObject->IsValid())
				{
					(*ErrorObject)->TryGetStringField(TEXT("code"), ErrorCode);
					(*ErrorObject)->TryGetStringField(TEXT("message"), ErrorMessage);
				}
			}

			UE_LOG(LogMyBondageLife, Warning, TEXT("Friends: %s %s -> %d %s %s"),
				*Verb, *Path, StatusCode, *ErrorCode, *ErrorMessage);

			if (bDedicatedRoomWrite && StatusCode == 409
				&& (ErrorCode == TEXT("STALE_GENERATION") || ErrorCode == TEXT("ROOM_STOPPED")))
			{
				ActiveSession->HandleStaleDedicatedWrite(JoinSerial);
				return;
			}

			if (OnDone)
			{
				OnDone(false, StatusCode, Json);
			}
		});

	Request->ProcessRequest();
}

void UMyBondageLifeAccountSubsystem::RefreshFriendsFromServer()
{
	FetchFriends({});
}

void UMyBondageLifeAccountSubsystem::FetchFriends(TFunction<void(bool)> OnDone)
{
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("GET"), TEXT("/friends"), nullptr,
		[WeakThis, OnDone = MoveTemp(OnDone)](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				if (OnDone) { OnDone(false); }
				return;
			}

			const TArray<TSharedPtr<FJsonValue>>* FriendsJson = nullptr;
			if (!Json->TryGetArrayField(TEXT("friends"), FriendsJson) || !FriendsJson)
			{
				if (OnDone) { OnDone(false); }
				return;
			}

			TArray<FMyBondageLifeFriendEntry> NewFriends;
			for (const TSharedPtr<FJsonValue>& Value : *FriendsJson)
			{
				const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
				if (!Item.IsValid())
				{
					continue;
				}

				FMyBondageLifeFriendEntry Entry;
				Item->TryGetStringField(TEXT("account"), Entry.AccountName);
				Item->TryGetStringField(TEXT("characterName"), Entry.CharacterName);

				double ClassValue = 1.0;
				if (Item->TryGetNumberField(TEXT("characterClass"), ClassValue))
				{
					Entry.CharacterClass = FMath::Clamp(static_cast<int32>(ClassValue), 1, 4);
				}

								Item->TryGetBoolField(TEXT("online"), Entry.bOnline);

				// Optional romance block: stage + timestamps.
				const TSharedPtr<FJsonObject>* RomanceObject = nullptr;
				if (Item->TryGetObjectField(TEXT("romance"), RomanceObject) && RomanceObject && RomanceObject->IsValid())
				{
					(*RomanceObject)->TryGetStringField(TEXT("stage"), Entry.RomanceStage);
					Entry.RomanceSince = ParseIsoField(*RomanceObject, TEXT("loverSince"));
					Entry.RomanceMarriedAt = ParseIsoField(*RomanceObject, TEXT("marriedAt"));
				}

				// Optional contract block: role is relative to the signed-in player.
				const TSharedPtr<FJsonObject>* ContractObject = nullptr;
				if (Item->TryGetObjectField(TEXT("contract"), ContractObject) && ContractObject && ContractObject->IsValid())
				{
					FString RoleText;
					(*ContractObject)->TryGetStringField(TEXT("role"), RoleText);
					Entry.ContractRole = ParseContractRole(RoleText);
					(*ContractObject)->TryGetStringField(TEXT("contractId"), Entry.ContractId);
					Entry.ContractSince = ParseIsoField(*ContractObject, TEXT("since"));
					Entry.ContractTrialEndsAt = ParseIsoField(*ContractObject, TEXT("trialEndsAt"));
					(*ContractObject)->TryGetStringField(TEXT("status"), Entry.ContractStatus);
				}

				if (!Entry.AccountName.IsEmpty())
				{
					NewFriends.Add(Entry);
				}
			}

			Self->Friends = MoveTemp(NewFriends);
			if (OnDone) { OnDone(true); }
			Self->OnFriendsChanged.Broadcast();
		});
}

void UMyBondageLifeAccountSubsystem::RequestAddFriend(const FString& TargetAccount)
{
	if (TargetAccount.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("account"), TargetAccount);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("POST"), TEXT("/friends/requests"), Body,
		[WeakThis, TargetAccount](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			Self->OnFriendRequestSent.Broadcast(bOk, TargetAccount);
		});
}

void UMyBondageLifeAccountSubsystem::RespondToFriendRequest(const FString& RequestId, bool bAccept, const FString& RequesterCharacterName)
{
	if (RequestId.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetBoolField(TEXT("accept"), bAccept);

	const FString Path = FString::Printf(TEXT("/friends/requests/%s/respond"), *RequestId);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("POST"), Path, Body,
		[WeakThis, bAccept, RequesterCharacterName](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Friends: answered request (%s) -> %s"),
				bAccept ? TEXT("accept") : TEXT("decline"), bOk ? TEXT("ok") : TEXT("failed"));

			if (bOk)
			{
				Self->RefreshFriendsFromServer();
			}

			Self->OnFriendRequestAnswered.Broadcast(bOk && bAccept);
		});
}

void UMyBondageLifeAccountSubsystem::RemoveFriendOnServer(const FString& TargetAccount)
{
	if (TargetAccount.IsEmpty())
	{
		return;
	}

	const FString Path = FString::Printf(TEXT("/friends/%s"), *TargetAccount);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("DELETE"), Path, nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (Self && bOk)
			{
				Self->RefreshFriendsFromServer();
			}
		});
}

void UMyBondageLifeAccountSubsystem::PollFriendRequests()
{
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("GET"), TEXT("/friends/requests?direction=incoming&status=pending"), nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}

			const TArray<TSharedPtr<FJsonValue>>* Requests = nullptr;
			if (!Json->TryGetArrayField(TEXT("requests"), Requests) || !Requests)
			{
				return;
			}

			for (const TSharedPtr<FJsonValue>& Value : *Requests)
			{
				const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
				if (!Item.IsValid())
				{
					continue;
				}

				FString RequestId;
				Item->TryGetStringField(TEXT("requestId"), RequestId);
				if (RequestId.IsEmpty() || Self->SeenRequestIds.Contains(RequestId))
				{
					continue;
				}

				FString FromName = TEXT("---");
				FString FromAccount;
				int32 FromClass = 1;

				const TSharedPtr<FJsonObject>* FromObject = nullptr;
				if (Item->TryGetObjectField(TEXT("from"), FromObject) && FromObject && FromObject->IsValid())
				{
					(*FromObject)->TryGetStringField(TEXT("characterName"), FromName);
					(*FromObject)->TryGetStringField(TEXT("account"), FromAccount);

					double ClassValue = 1.0;
					if ((*FromObject)->TryGetNumberField(TEXT("characterClass"), ClassValue))
					{
						FromClass = FMath::Clamp(static_cast<int32>(ClassValue), 1, 4);
					}
				}

				Self->SeenRequestIds.Add(RequestId);
				Self->OnFriendRequestReceived.Broadcast(RequestId, FromName);
			}
		});
}

void UMyBondageLifeAccountSubsystem::SendPresenceHeartbeat()
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("state"), TEXT("in_game"));

	SendFriendApiRequest(TEXT("POST"), TEXT("/presence/heartbeat"), Body, nullptr);
}

void UMyBondageLifeAccountSubsystem::StartFriendPolling()
{
	if (FriendPollHandle.IsValid())
	{
		return;
	}

	// One ticker covers the three periodic calls: requests, friend list, heartbeat.
	FriendPollHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,
		[this](float DeltaTime)
		{
			const double Now = FPlatformTime::Seconds();

			if (Now - LastRequestPollSeconds >= 8.0)
			{
				LastRequestPollSeconds = Now;
				PollFriendRequests();
				PollContractRequests();

			if (Now - LastContractRefreshSeconds >= 20.0)
			{
				LastContractRefreshSeconds = Now;
				RefreshContractState();
	RefreshRestraints();
	RefreshShopOwnership();
	RefreshShopState();
	RefreshContractState();

	// 登录后立刻拉一次自己的公开资料：UID 用于规则（听觉白名单）与个人信息显示。
	if (!AccountName.IsEmpty())
	{
		RequestUserProfile(AccountName);
	}

	// Realtime channel: pushes from the service replace the polling fallback.
	ConnectRealtime();
			}
			}

			if (Now - LastFriendsRefreshSeconds >= 10.0)
			{
				LastFriendsRefreshSeconds = Now;
				RefreshFriendsFromServer();
			}

			if (Now - LastHeartbeatSeconds >= 20.0)
			{
				LastHeartbeatSeconds = Now;
				SendPresenceHeartbeat();
			}

			return true;
		}), 1.0f);
}

void UMyBondageLifeAccountSubsystem::StopFriendPolling()
{
	if (FriendPollHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(FriendPollHandle);
		FriendPollHandle.Reset();
	}
}

void UMyBondageLifeAccountSubsystem::SendPresenceOffline()
{
	if (!bLoggedIn || Token.IsEmpty())
	{
		return;
	}

	// Fire and forget: the service marks lastSeenAt as expired so friends see the
	// offline state immediately instead of waiting for the presence window.
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	SendFriendApiRequest(TEXT("POST"), TEXT("/presence/offline"), Body, nullptr);

	UE_LOG(LogMyBondageLife, Log, TEXT("Friends: presence offline sent."));
}

void UMyBondageLifeAccountSubsystem::RequestUpdateHeight(float NewHeightScale)
{
	const float ClampedScale = FMath::Clamp(NewHeightScale, 0.5f, 2.0f);

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("heightScale"), ClampedScale);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	QueueBodyRequest(TEXT("PATCH"), TEXT("/users/me"), Body,
		[WeakThis, ClampedScale](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Height: update rejected (%d)."), StatusCode);
				return;
			}

			Self->HeightScale = ClampedScale;
			Self->OnHeightChanged.Broadcast(Self->HeightScale);

			UE_LOG(LogMyBondageLife, Log, TEXT("Height: stored %.2f."), Self->HeightScale);
		});
}

// ---------------------------------------------------------------------------
// Contracts (REST: /contracts/me, /contracts/requests, /contracts/{id})
// ---------------------------------------------------------------------------

void UMyBondageLifeAccountSubsystem::RefreshContractState()
{
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("GET"), TEXT("/contracts/me"), nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}

			const bool bPreviouslyHadMaster = Self->bHasMaster;
			Self->bHasMaster = false;
			Self->ContractAsSlave = FMyBondageLifeContractInfo();
			Self->ContractsAsMaster.Reset();

			const TSharedPtr<FJsonObject>* SlaveObject = nullptr;
			if (Json->TryGetObjectField(TEXT("asSlave"), SlaveObject) && SlaveObject && SlaveObject->IsValid())
			{
				Self->ContractAsSlave = ParseContractEntry(*SlaveObject, false);
				Self->bHasMaster = !Self->ContractAsSlave.ContractId.IsEmpty();
			}

			const TArray<TSharedPtr<FJsonValue>>* MasterArray = nullptr;
			if (Json->TryGetArrayField(TEXT("asMaster"), MasterArray) && MasterArray)
			{
				for (const TSharedPtr<FJsonValue>& Value : *MasterArray)
				{
					const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
					if (Item.IsValid())
					{
						Self->ContractsAsMaster.Add(ParseContractEntry(Item, true));
					}
				}
			}

			if (bPreviouslyHadMaster && !Self->bHasMaster)
			{
				if (Self->ViewedRulesAccount.IsEmpty() || Self->ViewedRulesAccount.Equals(Self->AccountName, ESearchCase::IgnoreCase))
				{
					Self->bHasMasterAccount = false;
				}
				Self->ClearOwnActiveRules();
			}

			// Any change invalidates the cached public profiles (they carry contract info).
			Self->UserProfiles.Reset();
			Self->UserProfileFetchSeconds.Reset();

			Self->OnContractsChanged.Broadcast();
		});
}

void UMyBondageLifeAccountSubsystem::RequestContract(const FString& TargetAccount, bool bFormal)
{
	if (TargetAccount.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("account"), TargetAccount);
	Body->SetStringField(TEXT("kind"), bFormal ? TEXT("formal") : TEXT("trial"));

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("POST"), TEXT("/contracts/requests"), Body,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			const FString ErrorCode = bOk ? FString() : ContractErrorCode(Json);
			UE_LOG(LogMyBondageLife, Log, TEXT("Contract: request sent (%s%s)."),
				bOk ? TEXT("ok") : TEXT("failed"), bOk ? TEXT("") : *FString::Printf(TEXT(", %s"), *ErrorCode));

			Self->OnContractActionFinished.Broadcast(bOk, ErrorCode, 1);

			if (bOk)
			{
				Self->RefreshContractState();
			}
		});
}

void UMyBondageLifeAccountSubsystem::RespondToContractRequest(const FString& RequestId, bool bAccept)
{
	if (RequestId.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetBoolField(TEXT("accept"), bAccept);

	UE_LOG(LogMyBondageLife, Log, TEXT("Contract: respond requestId=%s accept=%d (caller stack below)"), *RequestId, bAccept ? 1 : 0);
	FDebug::DumpStackTraceToLog(ELogVerbosity::Log);

	const FString Path = FString::Printf(TEXT("/contracts/requests/%s/respond"), *RequestId);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("POST"), Path, Body,
		[WeakThis, bAccept](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			const FString ErrorCode = bOk ? FString() : ContractErrorCode(Json);
			UE_LOG(LogMyBondageLife, Log, TEXT("Contract: respond %s (%s%s)."),
				bAccept ? TEXT("accept") : TEXT("decline"),
				bOk ? TEXT("ok") : TEXT("failed"),
				bOk ? TEXT("") : *FString::Printf(TEXT(", %s"), *ErrorCode));

			Self->OnContractActionFinished.Broadcast(bOk, ErrorCode, bAccept ? 2 : 4);

			if (bOk)
			{
				Self->RefreshContractState();
				Self->RefreshFriendsFromServer();
			}
		});
}

void UMyBondageLifeAccountSubsystem::DissolveContract(const FString& ContractId)
{
	if (ContractId.IsEmpty())
	{
		return;
	}

	const FString Path = FString::Printf(TEXT("/contracts/%s"), *ContractId);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("DELETE"), Path, nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			const FString ErrorCode = bOk ? FString() : ContractErrorCode(Json);
			UE_LOG(LogMyBondageLife, Log, TEXT("Contract: dissolve (%s%s)."),
				bOk ? TEXT("ok") : TEXT("failed"),
				bOk ? TEXT("") : *FString::Printf(TEXT(", %s"), *ErrorCode));

			Self->OnContractActionFinished.Broadcast(bOk, ErrorCode, 3);

			if (bOk)
			{
				Self->RefreshContractState();
				Self->RefreshFriendsFromServer();
			}
		});
}

void UMyBondageLifeAccountSubsystem::PollContractRequests()
{
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("GET"), TEXT("/contracts/requests?direction=incoming&status=pending"), nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}

			const TArray<TSharedPtr<FJsonValue>>* Requests = nullptr;
			if (!Json->TryGetArrayField(TEXT("requests"), Requests) || !Requests)
			{
				return;
			}

			for (const TSharedPtr<FJsonValue>& Value : *Requests)
			{
				const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
				if (!Item.IsValid())
				{
					continue;
				}

				FString RequestId;
				Item->TryGetStringField(TEXT("requestId"), RequestId);
				if (RequestId.IsEmpty() || Self->SeenContractRequestIds.Contains(RequestId))
				{
					continue;
				}

				FString KindText;
				Item->TryGetStringField(TEXT("kind"), KindText);

				FString FromName = TEXT("---");
				const TSharedPtr<FJsonObject>* FromObject = nullptr;
				if (Item->TryGetObjectField(TEXT("from"), FromObject) && FromObject && FromObject->IsValid())
				{
					(*FromObject)->TryGetStringField(TEXT("characterName"), FromName);
				}

				Self->SeenContractRequestIds.Add(RequestId);
				Self->OnContractRequestReceived.Broadcast(RequestId, FromName, KindText == TEXT("formal"));
			}
		});
}

EMyBondageLifeContractRole UMyBondageLifeAccountSubsystem::GetContractRoleWith(const FString& InAccountName) const
{
	for (const FMyBondageLifeFriendEntry& Entry : Friends)
	{
		if (Entry.AccountName == InAccountName)
		{
			return Entry.ContractRole;
		}
	}

	return EMyBondageLifeContractRole::None;
}

bool UMyBondageLifeAccountSubsystem::GetFriendEntry(const FString& InAccountName, FMyBondageLifeFriendEntry& OutEntry) const
{
	for (const FMyBondageLifeFriendEntry& Entry : Friends)
	{
		if (Entry.AccountName == InAccountName)
		{
			OutEntry = Entry;
			return true;
		}
	}
	return false;
}

void UMyBondageLifeAccountSubsystem::MarkAccountOwned(const FString& InAccountName)
{
	if (!InAccountName.IsEmpty() && !KnownOwnedAccounts.Contains(InAccountName))
	{
		KnownOwnedAccounts.Add(InAccountName);
	}
}

bool UMyBondageLifeAccountSubsystem::IsAccountKnownOwned(const FString& InAccountName) const
{
	return KnownOwnedAccounts.Contains(InAccountName);
}

void UMyBondageLifeAccountSubsystem::RequestUserProfile(const FString& InAccountName)
{
	FetchUserProfile(InAccountName, {});
}

void UMyBondageLifeAccountSubsystem::FetchUserProfile(const FString& InAccountName,
	TFunction<void(const FMyBondageLifeUserProfile*)> OnDone)
{
	if (InAccountName.IsEmpty())
	{
		if (OnDone) { OnDone(nullptr); }
		return;
	}

	// Small cache: the info panel is reopened often and the data changes rarely.
	// A cache hit stays silent on purpose - broadcasting here would re-enter the
	// panel refresh, which asks again, and so on forever.
	const double Now = FPlatformTime::Seconds();
	if (const double* LastFetch = UserProfileFetchSeconds.Find(InAccountName))
	{
		if (Now - *LastFetch < 10.0)
		{
			if (const FMyBondageLifeUserProfile* Cached = UserProfiles.Find(InAccountName))
			{
				if (OnDone) { OnDone(Cached); }
				return;
			}
		}
	}

	const FString Path = FString::Printf(TEXT("/users/%s"), *InAccountName);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("GET"), Path, nullptr,
		[WeakThis, InAccountName, OnDone = MoveTemp(OnDone)](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				if (OnDone) { OnDone(nullptr); }
				return;
			}

			FMyBondageLifeUserProfile Profile;
			Json->TryGetStringField(TEXT("account"), Profile.Account);

			// UID：优先字符串；兼容数字形式（uid / userId / id）
			FString UidText;
			if (Json->TryGetStringField(TEXT("uid"), UidText))
			{
				Profile.Uid = UidText;
			}
			else
			{
				double UidNumber = 0.0;
				if (Json->TryGetNumberField(TEXT("uid"), UidNumber))
				{
					Profile.Uid = FString::Printf(TEXT("%lld"), static_cast<int64>(UidNumber));
				}
			}
			Json->TryGetStringField(TEXT("characterName"), Profile.CharacterName);

			double ClassValue = 1.0;
			if (Json->TryGetNumberField(TEXT("characterClass"), ClassValue))
			{
				Profile.CharacterClass = FMath::Clamp(static_cast<int32>(ClassValue), 1, 4);
			}

			Json->TryGetBoolField(TEXT("online"), Profile.bOnline);
			const bool bHasAllowAllBondage = Json->TryGetBoolField(TEXT("allowAllBondage"), Profile.bAllowAllBondage);

			double OrgasmValue = 1.0;
			if (Json->TryGetNumberField(TEXT("orgasmControl"), OrgasmValue))
			{
				Profile.OrgasmControl = FMath::Clamp(static_cast<int32>(OrgasmValue), 0, 4);
			}
			Json->TryGetBoolField(TEXT("kneelForced"), Profile.bKneelForced);
			Json->TryGetStringField(TEXT("kneelForcedBy"), Profile.KneelForcedBy);

			double HairValue = 1.0;
			if (Json->TryGetNumberField(TEXT("hairIndex"), HairValue))
			{
				Profile.HairIndex = FMath::Clamp(static_cast<int32>(HairValue), 1, 64);
			}

			FString ProfileDifficulty;
			if (Json->TryGetStringField(TEXT("difficulty"), ProfileDifficulty) && !ProfileDifficulty.IsEmpty())
			{
				Profile.Difficulty = ProfileDifficulty;
			}
			Json->TryGetBoolField(TEXT("canChangeDifficulty"), Profile.bCanChangeDifficulty);
			double ProfileCooldown = 0.0;
			if (Json->TryGetNumberField(TEXT("difficultyCooldownSeconds"), ProfileCooldown))
			{
				Profile.DifficultyCooldownSeconds = FMath::Max(0, static_cast<int32>(ProfileCooldown));
			}

			double SkinValue = 1.0;
			if (Json->TryGetNumberField(TEXT("skinId"), SkinValue))
			{
				Profile.SkinId = FMath::Clamp(static_cast<int32>(SkinValue), 1, 64);
			}
			// 别人的档案不能覆盖自己的皮肤（否则打开好友衣柜会把自己皮肤重置）。
			if (Self->AccountName.Equals(InAccountName, ESearchCase::IgnoreCase))
			{
				Self->SkinId = Profile.SkinId;
				Self->OnSkinChanged.Broadcast(Self->SkinId);
				if (bHasAllowAllBondage)
				{
					Self->bAllowAllBondage = Profile.bAllowAllBondage;
				}
			}

			Profile.CreatedAt = ParseIsoField(Json, TEXT("createdAt"));

			const TSharedPtr<FJsonObject>* ContractObject = nullptr;
			if (Json->TryGetObjectField(TEXT("contract"), ContractObject) && ContractObject && ContractObject->IsValid())
			{
				FString RoleText;
				(*ContractObject)->TryGetStringField(TEXT("role"), RoleText);
				Profile.bHasMaster = true;
				Profile.bMasterIsFormal = RoleText == TEXT("slave");
				Profile.ContractSince = ParseIsoField(*ContractObject, TEXT("since"));

				const TSharedPtr<FJsonObject>* MasterObject = nullptr;
				if ((*ContractObject)->TryGetObjectField(TEXT("master"), MasterObject) && MasterObject && MasterObject->IsValid())
				{
					(*MasterObject)->TryGetStringField(TEXT("account"), Profile.MasterAccount);
					(*MasterObject)->TryGetStringField(TEXT("characterName"), Profile.MasterCharacterName);
				}
			}

			Self->UserProfiles.Add(InAccountName, Profile);
			Self->UserProfileFetchSeconds.Add(InAccountName, FPlatformTime::Seconds());
			if (OnDone) { OnDone(&Profile); }
			Self->OnUserProfileUpdated.Broadcast(InAccountName);
		});
}

bool UMyBondageLifeAccountSubsystem::GetUserProfile(const FString& InAccountName, FMyBondageLifeUserProfile& OutProfile) const
{
	if (const FMyBondageLifeUserProfile* Found = UserProfiles.Find(InAccountName))
	{
		OutProfile = *Found;
		return true;
	}
	return false;
}

void UMyBondageLifeAccountSubsystem::RequestUpdateHair(int32 NewHairIndex)
{
	const int32 ClampedIndex = FMath::Clamp(NewHairIndex, 1, 64);

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("hairIndex"), ClampedIndex);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	QueueBodyRequest(TEXT("PATCH"), TEXT("/users/me"), Body,
		[WeakThis, ClampedIndex](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Hair: update rejected (%d)."), StatusCode);
				return;
			}

			Self->HairIndex = ClampedIndex;
			Self->OnHairChanged.Broadcast(Self->HairIndex);

			UE_LOG(LogMyBondageLife, Log, TEXT("Hair: stored style %d."), Self->HairIndex);
		});
}

// ---------------------------------------------------------------------------
// Restraints (GET/PUT/DELETE /users/me/restraints)
// ---------------------------------------------------------------------------

void UMyBondageLifeAccountSubsystem::RefreshRestraints()
{
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("GET"), TEXT("/users/me/restraints"), nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}

			Self->EquippedRestraints.Reset();
			Self->EquippedRestraintGears.Reset();
			Self->EquippedRestraintAllowGroups.Reset();
			Self->EquippedRestraintOnStates.Reset();
			Self->RestraintLocks.Reset();
			Self->OwnRestraintColors.Reset();

			const TArray<TSharedPtr<FJsonValue>>* Equipped = nullptr;
			if (Json->TryGetArrayField(TEXT("equipped"), Equipped) && Equipped)
			{
				for (const TSharedPtr<FJsonValue>& Value : *Equipped)
				{
					const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
					if (!Item.IsValid())
					{
						continue;
					}

					double SlotValue = 0.0;
					FString ItemId;
					if (!Item->TryGetNumberField(TEXT("slot"), SlotValue) || !Item->TryGetStringField(TEXT("itemId"), ItemId))
					{
						continue;
					}

					const int32 SlotIndex = FMath::Clamp(static_cast<int32>(SlotValue), 0, FMyBondageLifeRestraintCatalog::SlotCount - 1);
					Self->EquippedRestraints.Add(SlotIndex, ItemId);
					double GearValue = 1.0;
					Item->TryGetNumberField(TEXT("gear"), GearValue);
					Self->EquippedRestraintGears.Add(SlotIndex, FMath::Clamp(static_cast<int32>(GearValue), 1, 3));
					double AllowGroupValue = 1.0;
					Item->TryGetNumberField(TEXT("allowGroup"), AllowGroupValue);
					Self->EquippedRestraintAllowGroups.Add(SlotIndex, FMath::Clamp(static_cast<int32>(AllowGroupValue), 1, 4));
					bool bIsOn = true;
					Item->TryGetBoolField(TEXT("isOn"), bIsOn);
					Self->EquippedRestraintOnStates.Add(SlotIndex, bIsOn);

					TMap<int32, FString> RestraintCols;
					ParseOutfitColors(Item, RestraintCols);
					Self->OwnRestraintColors.Add(SlotIndex, RestraintCols);

					const TSharedPtr<FJsonObject>* LockObject = nullptr;
					if (!Item->TryGetObjectField(TEXT("lock"), LockObject) || !LockObject || !LockObject->IsValid())
					{
						continue;
					}

					FMyBondageLifeRestraintLock Lock;
					double LockType = 0.0;
					LockObject->Get()->TryGetNumberField(TEXT("lockType"), LockType);
					Lock.LockType = static_cast<int32>(LockType);
					LockObject->Get()->TryGetStringField(TEXT("lockedBy"), Lock.LockedBy);
					LockObject->Get()->TryGetStringField(TEXT("lockedByName"), Lock.LockedByName);
					LockObject->Get()->TryGetBoolField(TEXT("canUnlock"), Lock.bCanUnlock);
					LockObject->Get()->TryGetStringField(TEXT("unlockReason"), Lock.UnlockReason);

					FString ExpiresAt;
					if (LockObject->Get()->TryGetStringField(TEXT("expiresAt"), ExpiresAt) && !ExpiresAt.IsEmpty())
					{
						Lock.bHasExpiry = FDateTime::ParseIso8601(*ExpiresAt, Lock.ExpiresAt);
					}

					if (Lock.LockType > 0)
					{
						Self->RestraintLocks.Add(SlotIndex, Lock);
					}
				}
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: %d slot(s) equipped."), Self->EquippedRestraints.Num());
			Self->OnRestraintsChanged.Broadcast();
			if (!Self->EquippedHandItem.IsEmpty() && Self->HasEquippedArmRestraint())
			{
				Self->UnequipHandItem();
			}
		});
}

void UMyBondageLifeAccountSubsystem::AnnounceRestraintChange(const FString& Target, const FString& ItemId, bool bEquipped)
{
	const auto* Item = ItemId.IsEmpty() ? nullptr : FMyBondageLifeRestraintCatalog::Find(FName(*ItemId));
	auto* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	auto* Pawn = PC ? Cast<AMyBondageLifeCharacter>(PC->GetPawn()) : nullptr;
	if (!Item || !Pawn)
	{
		return;
	}
	const bool bSelf = Target.IsEmpty() || Target.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Actor = CharacterName.IsEmpty() ? AccountName : CharacterName;
	FString TargetName = Target;
	FMyBondageLifeFriendEntry Entry;
	if (!bSelf && GetFriendEntry(Target, Entry) && !Entry.CharacterName.IsEmpty())
	{
		TargetName = Entry.CharacterName;
	}
	const FString Label = bSelf ? FString(TEXT("自己")) : TargetName;
	const FString Message = bEquipped
		? FString::Printf(TEXT("%s成功对%s使用了[%s]"), *Actor, *Label, *Item->Name)
		: FString::Printf(TEXT("%s解除了%s的[%s]"), *Actor, *Label, *Item->Name);
	Pawn->ServerAnnounceSystemMessage(Message);
}

void UMyBondageLifeAccountSubsystem::AnnounceLockChange(const FString& Target, int32 Slot, int32 LockType, const FString& ItemId)
{
	const auto* Item = ItemId.IsEmpty() ? nullptr : FMyBondageLifeRestraintCatalog::Find(FName(*ItemId));
	auto* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	auto* Pawn = PC ? Cast<AMyBondageLifeCharacter>(PC->GetPawn()) : nullptr;
	if (!Item || !Pawn)
	{
		return;
	}

	static const TCHAR* LockNames[] = {
		TEXT(""), TEXT("主人锁"), TEXT("主人计时锁"), TEXT("普通挂锁"),
		TEXT("密码锁"), TEXT("计时锁"), TEXT("恋人锁")
	};
	const int32 LockIndex = FMath::Clamp(LockType, 0, 6);
	const FString LockName = LockNames[LockIndex];
	if (LockName.IsEmpty())
	{
		return;
	}

	const bool bSelf = Target.IsEmpty() || Target.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Actor = CharacterName.IsEmpty() ? AccountName : CharacterName;
	FString Message;
	if (bSelf)
	{
		Message = FString::Printf(TEXT("%s给自己的%s添加了%s"), *Actor, *Item->Name, *LockName);
	}
	else
	{
		FString TargetName = Target;
		FMyBondageLifeFriendEntry Entry;
		if (GetFriendEntry(Target, Entry) && !Entry.CharacterName.IsEmpty())
		{
			TargetName = Entry.CharacterName;
		}
		else if (const FMyBondageLifeUserProfile* Profile = UserProfiles.Find(Target))
		{
			if (!Profile->CharacterName.IsEmpty())
			{
				TargetName = Profile->CharacterName;
			}
		}
		Message = FString::Printf(TEXT("%s给%s的%s添加了%s"), *Actor, *TargetName, *Item->Name, *LockName);
	}
	Pawn->ServerAnnounceSystemMessage(Message);
}

void UMyBondageLifeAccountSubsystem::AnnounceGearChange(const FString& TargetAccount, const FString& ItemId, int32 NewGear, const FString& TargetDisplayName)
{
	const auto* Item = ItemId.IsEmpty() ? nullptr : FMyBondageLifeRestraintCatalog::Find(FName(*ItemId));
	auto* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	auto* Pawn = PC ? Cast<AMyBondageLifeCharacter>(PC->GetPawn()) : nullptr;
	if (!Item || !Pawn || NewGear < 1)
	{
		return;
	}

	const bool bSelf = TargetAccount.IsEmpty() || TargetAccount.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Actor = CharacterName.IsEmpty() ? AccountName : CharacterName;
	FString TargetCharacterName = bSelf ? Actor : TargetDisplayName;
	if (!bSelf && TargetCharacterName.IsEmpty())
	{
		FMyBondageLifeFriendEntry Entry;
		if (GetFriendEntry(TargetAccount, Entry) && !Entry.CharacterName.IsEmpty())
		{
			TargetCharacterName = Entry.CharacterName;
		}
		else if (const FMyBondageLifeUserProfile* Profile = UserProfiles.Find(TargetAccount))
		{
			if (!Profile->CharacterName.IsEmpty())
			{
				TargetCharacterName = Profile->CharacterName;
			}
		}
		else
		{
			TargetCharacterName = TargetAccount;
		}
	}

	const FString Message = FString::Printf(TEXT("%s\u8C03\u8282\u4E86%s\u7684[%s]\u6863\u4F4D\u8FBE\u5230%d\u6863"),
		*Actor, *TargetCharacterName, *Item->Name, NewGear);
	Pawn->ServerAnnounceSystemMessage(Message);
}

void UMyBondageLifeAccountSubsystem::AnnouncePowerChange(const FString& TargetAccount, const FString& ItemId, bool bIsOn, const FString& TargetDisplayName)
{
	const auto* Item = ItemId.IsEmpty() ? nullptr : FMyBondageLifeRestraintCatalog::Find(FName(*ItemId));
	auto* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	auto* Pawn = PC ? Cast<AMyBondageLifeCharacter>(PC->GetPawn()) : nullptr;
	if (!Item || !Pawn)
	{
		return;
	}

	const bool bSelf = TargetAccount.IsEmpty() || TargetAccount.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Actor = CharacterName.IsEmpty() ? AccountName : CharacterName;
	FString TargetCharacterName = bSelf ? Actor : TargetDisplayName;
	if (!bSelf && TargetCharacterName.IsEmpty())
	{
		FMyBondageLifeFriendEntry Entry;
		if (GetFriendEntry(TargetAccount, Entry) && !Entry.CharacterName.IsEmpty())
		{
			TargetCharacterName = Entry.CharacterName;
		}
		else if (const FMyBondageLifeUserProfile* Profile = UserProfiles.Find(TargetAccount))
		{
			if (!Profile->CharacterName.IsEmpty())
			{
				TargetCharacterName = Profile->CharacterName;
			}
		}
		else
		{
			TargetCharacterName = TargetAccount;
		}
	}

	const FString Message = bIsOn
		? FString::Printf(TEXT("%s\u6253\u5F00\u4E86%s\u7684%s"), *Actor, *TargetCharacterName, *Item->Name)
		: FString::Printf(TEXT("%s\u5173\u95ED\u4E86%s\u7684%s"), *Actor, *TargetCharacterName, *Item->Name);
	Pawn->ServerAnnounceSystemMessage(Message);
}

void UMyBondageLifeAccountSubsystem::AnnounceRestraintShock(const FString& TargetAccount, const FString& ItemId, const FString& TargetDisplayName)
{
	const auto* Item = ItemId.IsEmpty() ? nullptr : FMyBondageLifeRestraintCatalog::Find(FName(*ItemId));
	auto* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	auto* Pawn = PC ? Cast<AMyBondageLifeCharacter>(PC->GetPawn()) : nullptr;
	if (!Item || !Item->IsElectricToy() || !Pawn)
	{
		return;
	}

	const bool bSelf = TargetAccount.IsEmpty() || TargetAccount.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Actor = CharacterName.IsEmpty() ? AccountName : CharacterName;
	FString TargetCharacterName = bSelf ? Actor : TargetDisplayName;
	if (!bSelf && TargetCharacterName.IsEmpty())
	{
		FMyBondageLifeFriendEntry Entry;
		if (GetFriendEntry(TargetAccount, Entry) && !Entry.CharacterName.IsEmpty())
		{
			TargetCharacterName = Entry.CharacterName;
		}
		else if (const FMyBondageLifeUserProfile* Profile = UserProfiles.Find(TargetAccount))
		{
			if (!Profile->CharacterName.IsEmpty())
			{
				TargetCharacterName = Profile->CharacterName;
			}
		}
		else
		{
			TargetCharacterName = TargetAccount;
		}
	}

	const FString Message = FString::Printf(TEXT("%s使用%s电了%s一下。"),
		*Actor, *Item->Name, *TargetCharacterName);
	Pawn->ServerAnnounceSystemMessage(Message);
}

void UMyBondageLifeAccountSubsystem::EquipRestraint(int32 Slot, const FString& ItemId)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount || ItemId.IsEmpty())
	{
		return;
	}

	// Optimistic local update so the character changes immediately.
	EquippedRestraints.Add(Slot, ItemId);
	EquippedRestraintGears.Add(Slot, 1);
	EquippedRestraintAllowGroups.Add(Slot, 1);
	EquippedRestraintOnStates.Add(Slot, true);
	OnRestraintsChanged.Broadcast();

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("itemId"), ItemId);

	const FString Path = FString::Printf(TEXT("/users/me/restraints/%d"), Slot);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("PUT"), Path, Body,
		[WeakThis, ItemId](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: equip %s (%d)."), bOk ? TEXT("ok") : TEXT("failed"), StatusCode);

			if (bOk)
			{
				Self->AnnounceRestraintChange(FString(), ItemId, true);
			}
			// Re-sync so a rejected item does not stay on screen.
			else
			{
				Self->HandleWardrobeOwnershipRejected(false, FString(), StatusCode, Json);
				Self->RefreshRestraints();
			}
		});
}

void UMyBondageLifeAccountSubsystem::UnequipRestraint(int32 Slot)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount)
	{
		return;
	}

	const FString RemovedItemId = GetEquippedRestraint(Slot);
	EquippedRestraints.Remove(Slot);
	EquippedRestraintGears.Remove(Slot);
	EquippedRestraintAllowGroups.Remove(Slot);
	EquippedRestraintOnStates.Remove(Slot);
	OnRestraintsChanged.Broadcast();

	// 前置被解除：依赖它的拘束一并解除（无视锁）。
	if (!RemovedItemId.IsEmpty())
	{
		const FName RemovedId(*RemovedItemId);
		TArray<int32> DependentSlots;
		for (const TPair<int32, FString>& Pair : EquippedRestraints)
		{
			const FMyBondageLifeRestraintItem* Worn = FMyBondageLifeRestraintCatalog::Find(FName(*Pair.Value));
			if (Worn && Worn->MustEquipId == RemovedId)
			{
				DependentSlots.Add(Pair.Key);
			}
		}
		for (int32 DependentSlot : DependentSlots)
		{
			UnequipRestraint(DependentSlot);
		}
	}

	const FString Path = FString::Printf(TEXT("/users/me/restraints/%d"), Slot);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("DELETE"), Path, nullptr,
		[WeakThis, RemovedItemId](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			if (auto* Self = WeakThis.Get())
			{
				if (bOk)
				{
					FString ConfirmedItemId = RemovedItemId;
					if (Json && Json->HasField(TEXT("removedItemId")))
					{
						ConfirmedItemId.Reset();
						Json->TryGetStringField(TEXT("removedItemId"), ConfirmedItemId);
					}
					Self->AnnounceRestraintChange(FString(), ConfirmedItemId, false);
				}
				else
				{
					Self->RefreshRestraints();
				}
			}
		});
}

FString UMyBondageLifeAccountSubsystem::GetEquippedRestraint(int32 Slot) const
{
	if (const FString* Found = EquippedRestraints.Find(Slot))
	{
		return *Found;
	}
	return FString();
}

int32 UMyBondageLifeAccountSubsystem::GetEquippedRestraintGear(int32 Slot) const
{
	if (const int32* Found = EquippedRestraintGears.Find(Slot))
	{
		return FMath::Clamp(*Found, 1, 3);
	}
	return 1;
}

int32 UMyBondageLifeAccountSubsystem::GetEquippedRestraintAllowGroup(int32 Slot) const
{
	if (const int32* Found = EquippedRestraintAllowGroups.Find(Slot))
	{
		return FMath::Clamp(*Found, 1, 4);
	}
	return 1;
}

bool UMyBondageLifeAccountSubsystem::GetEquippedRestraintIsOn(int32 Slot) const
{
	if (const bool* Found = EquippedRestraintOnStates.Find(Slot))
	{
		return *Found;
	}
	return true;
}

bool UMyBondageLifeAccountSubsystem::HasRestraintLock(int32 Slot) const
{
	return RestraintLocks.Contains(Slot);
}

FMyBondageLifeRestraintLock UMyBondageLifeAccountSubsystem::GetRestraintLock(int32 Slot) const
{
	if (const FMyBondageLifeRestraintLock* Found = RestraintLocks.Find(Slot))
	{
		return *Found;
	}
	return FMyBondageLifeRestraintLock();
}

void UMyBondageLifeAccountSubsystem::LockRestraint(int32 Slot, int32 LockType, int32 DurationSeconds, const FString& Password)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount || LockType < 1 || LockType > 6)
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("lockType"), LockType);
	if (DurationSeconds > 0)
	{
		Body->SetNumberField(TEXT("durationSeconds"), DurationSeconds);
	}
	if (!Password.IsEmpty())
	{
		Body->SetStringField(TEXT("password"), Password);
	}

	// The lock routes do not resolve "me": use the real account name.
	const FString Owner = AccountName.IsEmpty() ? TEXT("me") : AccountName;
	const FString Path = FString::Printf(TEXT("/users/%s/restraints/%d/lock"), *Owner, Slot);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString LockedItemId = GetEquippedRestraint(Slot);

	SendFriendApiRequest(TEXT("POST"), Path, Body,
		[WeakThis, Slot, LockType, LockedItemId](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: lock %s (%d)."), bOk ? TEXT("ok") : TEXT("failed"), StatusCode);

			if (bOk)
			{
				Self->AnnounceLockChange(FString(), Slot, LockType, LockedItemId);
			}
			// Always re-read: the server owns the rules (canUnlock, expiry, ...).
			Self->RefreshRestraints();
		});
}

void UMyBondageLifeAccountSubsystem::UnlockRestraint(int32 Slot, const FString& Password)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount)
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	if (!Password.IsEmpty())
	{
		Body->SetStringField(TEXT("password"), Password);
	}

	const FString Owner = AccountName.IsEmpty() ? TEXT("me") : AccountName;
	const FString Path = FString::Printf(TEXT("/users/%s/restraints/%d/lock"), *Owner, Slot);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("DELETE"), Path, Body,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: unlock %s (%d)."), bOk ? TEXT("ok") : TEXT("failed"), StatusCode);
			Self->RefreshRestraints();
		});
}
// ---------------------------------------------------------------------------
// Notifications (message center): friend requests + contract requests merged
// ---------------------------------------------------------------------------

void UMyBondageLifeAccountSubsystem::MergeNotifications(const TArray<FMyBondageLifeNotification>& Fetched, bool bFriendKind)
{
	const FString Prefix = bFriendKind ? TEXT("f:") : TEXT("c:");

	// 已经点过同意/拒绝、服务器还没处理完的请求不要重新加回列表。
	TArray<FMyBondageLifeNotification> Visible;
	for (const FMyBondageLifeNotification& Item : Fetched)
	{
		if (!ResolvingNotificationIds.Contains(Item.Id))
		{
			Visible.Add(Item);
		}
	}

	// 先比较：同一类通知的 id 集合没变化就不重建、不广播（省 UMG 重建）。
	TArray<FString> ExistingIds;
	for (const FMyBondageLifeNotification& Item : PendingNotifications)
	{
		if (Item.Id.StartsWith(Prefix))
		{
			ExistingIds.Add(Item.Id);
		}
	}
	TArray<FString> FetchedIds;
	for (const FMyBondageLifeNotification& Item : Visible)
	{
		FetchedIds.Add(Item.Id);
	}
	ExistingIds.Sort();
	FetchedIds.Sort();
	if (ExistingIds == FetchedIds && !FetchedIds.IsEmpty())
	{
		return;
	}

	// Keep the other kind, replace this one.
	PendingNotifications.RemoveAll([&Prefix](const FMyBondageLifeNotification& Item)
	{
		return Item.Id.StartsWith(Prefix);
	});
	PendingNotifications.Append(Visible);

	// New ones: tell the UI (chat notice + red dot).
	for (const FMyBondageLifeNotification& Item : Visible)
	{
		if (!NotifiedNotificationIds.Contains(Item.Id))
		{
			NotifiedNotificationIds.Add(Item.Id);
			OnNotificationAdded.Broadcast(Item);
		}
	}

	OnNotificationsChanged.Broadcast();
}

void UMyBondageLifeAccountSubsystem::RefreshNotifications()
{
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("GET"), TEXT("/friends/requests?direction=incoming&status=pending"), nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}

			const TArray<TSharedPtr<FJsonValue>>* Requests = nullptr;
			if (!Json->TryGetArrayField(TEXT("requests"), Requests) || !Requests)
			{
				return;
			}

			TArray<FMyBondageLifeNotification> Fetched;
			for (const TSharedPtr<FJsonValue>& Value : *Requests)
			{
				const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
				if (!Item.IsValid())
				{
					continue;
				}

				FMyBondageLifeNotification Entry;
				Item->TryGetStringField(TEXT("requestId"), Entry.Id);
				if (Entry.Id.IsEmpty())
				{
					continue;
				}

				const TSharedPtr<FJsonObject>* FromObject = nullptr;
				if (Item->TryGetObjectField(TEXT("from"), FromObject) && FromObject && FromObject->IsValid())
				{
					(*FromObject)->TryGetStringField(TEXT("account"), Entry.Account);
					(*FromObject)->TryGetStringField(TEXT("characterName"), Entry.CharacterName);
				}

				if (Entry.CharacterName.IsEmpty())
				{
					Entry.CharacterName = Entry.Account.IsEmpty() ? FString(TEXT("---")) : Entry.Account;
				}

				Entry.Id = TEXT("f:") + Entry.Id;
				Entry.Type = EMyBondageLifeNotificationType::FriendRequest;
				Fetched.Add(Entry);
			}

			Self->MergeNotifications(Fetched, true);
		});

	SendFriendApiRequest(TEXT("GET"), TEXT("/contracts/requests?direction=incoming&status=pending"), nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}

			const TArray<TSharedPtr<FJsonValue>>* Requests = nullptr;
			if (!Json->TryGetArrayField(TEXT("requests"), Requests) || !Requests)
			{
				return;
			}

			TArray<FMyBondageLifeNotification> Fetched;
			for (const TSharedPtr<FJsonValue>& Value : *Requests)
			{
				const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
				if (!Item.IsValid())
				{
					continue;
				}

				FMyBondageLifeNotification Entry;
				Item->TryGetStringField(TEXT("requestId"), Entry.Id);
				if (Entry.Id.IsEmpty())
				{
					continue;
				}

				const TSharedPtr<FJsonObject>* FromObject = nullptr;
				if (Item->TryGetObjectField(TEXT("from"), FromObject) && FromObject && FromObject->IsValid())
				{
					(*FromObject)->TryGetStringField(TEXT("account"), Entry.Account);
					(*FromObject)->TryGetStringField(TEXT("characterName"), Entry.CharacterName);
				}

				if (Entry.CharacterName.IsEmpty())
				{
					Entry.CharacterName = Entry.Account.IsEmpty() ? FString(TEXT("---")) : Entry.Account;
				}

				FString Kind;
				Item->TryGetStringField(TEXT("kind"), Kind);
				const bool bTrial = !Kind.Equals(TEXT("formal"), ESearchCase::IgnoreCase);

				Entry.Id = TEXT("c:") + Entry.Id;
				Entry.Type = bTrial
					? EMyBondageLifeNotificationType::ContractTrial
					: EMyBondageLifeNotificationType::ContractFormal;
				Fetched.Add(Entry);
			}

			Self->MergeNotifications(Fetched, false);

			Self->RefreshRomanceNotifications();
		});
}


void UMyBondageLifeAccountSubsystem::RefreshRomanceNotifications()
{
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("GET"), TEXT("/romance/requests?direction=incoming&status=pending"), nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}

			const TArray<TSharedPtr<FJsonValue>>* Requests = nullptr;
			if (!Json->TryGetArrayField(TEXT("requests"), Requests) || !Requests)
			{
				return;
			}

			TArray<FMyBondageLifeNotification> Fetched;
			for (const TSharedPtr<FJsonValue>& Value : *Requests)
			{
				const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
				if (!Item.IsValid())
				{
					continue;
				}

				FMyBondageLifeNotification Entry;
				Item->TryGetStringField(TEXT("requestId"), Entry.Id);
				if (Entry.Id.IsEmpty())
				{
					continue;
				}

				const TSharedPtr<FJsonObject>* FromObject = nullptr;
				if (Item->TryGetObjectField(TEXT("from"), FromObject) && FromObject && FromObject->IsValid())
				{
					(*FromObject)->TryGetStringField(TEXT("account"), Entry.Account);
					(*FromObject)->TryGetStringField(TEXT("characterName"), Entry.CharacterName);
				}

				if (Entry.CharacterName.IsEmpty())
				{
					Entry.CharacterName = Entry.Account.IsEmpty() ? FString(TEXT("---")) : Entry.Account;
				}

				FString Kind;
				Item->TryGetStringField(TEXT("kind"), Kind);
				const bool bMarriage = Kind.Equals(TEXT("marriage"), ESearchCase::IgnoreCase);

				Self->RomanceRequestInfo.Add(Entry.Id, Entry.CharacterName + TEXT("|") + (bMarriage ? TEXT("marriage") : TEXT("lover")));

			Entry.Id = TEXT("r:") + Entry.Id;
				Entry.Type = bMarriage
					? EMyBondageLifeNotificationType::MarriageRequest
					: EMyBondageLifeNotificationType::RomanceRequest;
				Fetched.Add(Entry);
			}

			Fetched.RemoveAll([Self](const FMyBondageLifeNotification& Item)
			{
			return Self->PendingNotifications.ContainsByPredicate([&Item](const FMyBondageLifeNotification& Existing)
			{
				return Existing.Id == Item.Id;
			});
		});

		if (Fetched.Num() > 0)
	{
		Self->MergeNotifications(Fetched, false);
	}
		});
}

void UMyBondageLifeAccountSubsystem::ResolveNotification(const FString& Id, bool bAccept)
{
	FString RawId = Id;
	ResolvingNotificationIds.Add(Id);
	if (UWorld* ResolveWorld = GetWorld())
	{
		FTimerHandle ClearHandle;
		TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakSelf(this);
		ResolveWorld->GetTimerManager().SetTimer(ClearHandle, FTimerDelegate::CreateWeakLambda(this, [WeakSelf, Id]()
		{
			if (UMyBondageLifeAccountSubsystem* Self = WeakSelf.Get())
			{
				Self->ResolvingNotificationIds.Remove(Id);
			}
		}), 8.0f, false);
	}
	FString TargetCharacterName;
	bool bFriendKind = false;

	if (Id.StartsWith(TEXT("r:")))
	{
		RawId = Id.RightChop(2);
		RespondToRomanceRequest(RawId, bAccept);
		PendingNotifications.RemoveAll([&Id](const FMyBondageLifeNotification& Item)
		{
			return Item.Id == Id;
		});
		OnNotificationsChanged.Broadcast();
		return;
	}

	if (Id.StartsWith(TEXT("f:")))
	{
		RawId = Id.RightChop(2);
		bFriendKind = true;
	}
	else if (Id.StartsWith(TEXT("c:")))
	{
		RawId = Id.RightChop(2);
	}

	for (const FMyBondageLifeNotification& Item : PendingNotifications)
	{
		if (Item.Id == Id)
		{
			TargetCharacterName = Item.CharacterName;
			LastNotificationCharacterName = Item.CharacterName;
			break;
		}
	}

	if (bFriendKind)
	{
		RespondToFriendRequest(RawId, bAccept, TargetCharacterName);
	}
	else
	{
		RespondToContractRequest(RawId, bAccept);
	}

	PendingNotifications.RemoveAll([&Id](const FMyBondageLifeNotification& Item)
	{
		return Item.Id == Id;
	});
	OnNotificationsChanged.Broadcast();

	RefreshNotifications();
	RefreshRomances();
	RefreshTractionState();
	RefreshFriendsFromServer();
	RefreshContractState();
}

// ---------------------------------------------------------------------------
// Outfits (no locks, friend-editable)
// ---------------------------------------------------------------------------

void UMyBondageLifeAccountSubsystem::RefreshOutfits(const FString& InAccount)
{
	const FString Target = InAccount.IsEmpty() ? FString(TEXT("me")) : InAccount;
	const bool bOwn = Target.Equals(TEXT("me"), ESearchCase::IgnoreCase)
		|| Target.Equals(AccountName, ESearchCase::IgnoreCase);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString Path = FString::Printf(TEXT("/users/%s/outfits"), *Target);

	SendFriendApiRequest(TEXT("GET"), Path, nullptr,
		[WeakThis, bOwn, Revision = bOwn ? ++OwnOutfitSnapshotRevision : 0](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid() || (bOwn && Revision != Self->OwnOutfitSnapshotRevision))
			{
				return;
			}

			TMap<int32, FString> Parsed;
			TMap<int32, TMap<int32, FString>> ColorResult;
			const TArray<TSharedPtr<FJsonValue>>* Equipped = nullptr;
			if (Json->TryGetArrayField(TEXT("equipped"), Equipped) && Equipped)
			{
				for (const TSharedPtr<FJsonValue>& Value : *Equipped)
				{
					const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
					if (!Item.IsValid())
					{
						continue;
					}

					double SlotValue = 0.0;
					FString ItemId;
					if (Item->TryGetNumberField(TEXT("slot"), SlotValue) &&
						Item->TryGetStringField(TEXT("itemId"), ItemId) && !ItemId.IsEmpty())
					{
						const int32 ParsedSlot = FMath::Clamp(static_cast<int32>(SlotValue), 0, FMyBondageLifeOutfitCatalog::SlotCount - 1);
					Parsed.Add(ParsedSlot, ItemId);

					TMap<int32, FString> ParsedColors;
					ParseOutfitColors(Item, ParsedColors);
					UE_LOG(LogMyBondageLife, Log, TEXT("Outfit colors: slot=%d item=%s c1=%s c2=%s c3=%s"), ParsedSlot, *ItemId, ParsedColors.Contains(1) ? *ParsedColors[1] : TEXT("-"), ParsedColors.Contains(2) ? *ParsedColors[2] : TEXT("-"), ParsedColors.Contains(3) ? *ParsedColors[3] : TEXT("-"));
					ColorResult.Add(ParsedSlot, ParsedColors);
					}
				}
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Outfit: fetched %d item(s) for self (own=%d)."), Parsed.Num(), bOwn ? 1 : 0);

			if (bOwn)
			{
				Self->EquippedOutfits = Parsed;
				Self->OwnOutfitColors = ColorResult;
				{
					TArray<FString> Flat;
					Flat.SetNumZeroed(FMyBondageLifeOutfitCatalog::SlotCount * 3);
					for (const TPair<int32, TMap<int32, FString>>& SlotPair : ColorResult)
					{
						for (int32 Channel = 1; Channel <= 3; ++Channel)
						{
							if (const FString* Hex = SlotPair.Value.Find(Channel))
							{
								const int32 Index = SlotPair.Key * 3 + (Channel - 1);
								if (Flat.IsValidIndex(Index)) { Flat[Index] = *Hex; }
							}
						}
					}
					if (APlayerController* PC = Self->GetGameInstance() ? Self->GetGameInstance()->GetFirstLocalPlayerController() : nullptr)
					{
						if (AMyBondageLifeCharacter* Char = Cast<AMyBondageLifeCharacter>(PC->GetPawn()))
						{
							Char->SetOutfitColors(Flat);
						}
					}
				}
			}
			else
			{
				Self->ViewedOutfits = Parsed;
			}
			Self->OnOutfitsChanged.Broadcast();
		});
}

void UMyBondageLifeAccountSubsystem::EquipOutfit(int32 Slot, const FString& ItemId)
{
	EquipOutfitFor(FString(), Slot, ItemId);
}

void UMyBondageLifeAccountSubsystem::UnequipOutfit(int32 Slot)
{
	UnequipOutfitFor(FString(), Slot);
}

void UMyBondageLifeAccountSubsystem::EquipOutfitFor(const FString& Owner, int32 Slot, const FString& ItemId)
{
	if (ItemId.IsEmpty() || Slot < 0 || Slot >= FMyBondageLifeOutfitCatalog::SlotCount)
	{
		return;
	}

	const bool bOwn = Owner.IsEmpty() || Owner.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : Owner;
	if (!OwnsOutfitForAccount(Owner, FName(*ItemId)))
	{
		OnSystemChatMessage.Broadcast(bOwn ? TEXT("你尚未拥有这件衣物，无法穿戴。")
			: TEXT("对方未拥有这件衣物，或其拥有列表尚未加载。"));
		RefreshOutfitOwnershipForAccount(Owner);
		return;
	}

	if (bOwn)
	{
		EquippedOutfits.Add(Slot, ItemId);
		OnOutfitsChanged.Broadcast();
	}
	else
	{
		OtherOutfits.FindOrAdd(Target).Add(Slot, ItemId);
		OnAccountOutfitsChanged.Broadcast(Target);
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("itemId"), ItemId);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString Path = FString::Printf(TEXT("/users/%s/outfits/%d"), *FGenericPlatformHttp::UrlEncode(Target), Slot);

	SendFriendApiRequest(TEXT("PUT"), Path, Body,
		[WeakThis, Slot, Owner, bOwn](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			if (UMyBondageLifeAccountSubsystem* Self = WeakThis.Get())
			{
				FString Detail;
				if (Json.IsValid())
				{
					const TSharedPtr<FJsonObject>* ErrorObject = nullptr;
					if (Json->TryGetObjectField(TEXT("error"), ErrorObject) && ErrorObject)
					{
						FString Code;
						FString Message;
						(*ErrorObject)->TryGetStringField(TEXT("code"), Code);
						(*ErrorObject)->TryGetStringField(TEXT("message"), Message);
						Detail = FString::Printf(TEXT(" %s: %s"), *Code, *Message);
					}
				}
				UE_LOG(LogMyBondageLife, Log, TEXT("Outfit: equip slot %d %s (%d)%s."),
					Slot, bOk ? TEXT("ok") : TEXT("failed"), StatusCode, *Detail);
				if (!bOk)
				{
					Self->HandleWardrobeOwnershipRejected(true, Owner, StatusCode, Json);
					if (bOwn) { Self->RefreshOutfits(FString()); }
					else { Self->RefreshOutfitsForAccount(Owner); }
				}
			}
		});
}

void UMyBondageLifeAccountSubsystem::UnequipOutfitFor(const FString& Owner, int32 Slot)
{
	if (Slot < 0 || Slot >= FMyBondageLifeOutfitCatalog::SlotCount)
	{
		return;
	}

	const bool bOwn = Owner.IsEmpty() || Owner.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : Owner;

	UE_LOG(LogMyBondageLife, Log, TEXT("Outfit: unequip slot %d (owner '%s')."), Slot, *Owner);

	if (bOwn)
	{
		EquippedOutfits.Remove(Slot);
		OnOutfitsChanged.Broadcast();
	}
	else
	{
		OtherOutfits.FindOrAdd(Target).Remove(Slot);
		OnAccountOutfitsChanged.Broadcast(Target);
	}

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString Path = FString::Printf(TEXT("/users/%s/outfits/%d"), *Target, Slot);

	SendFriendApiRequest(TEXT("DELETE"), Path, nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			if (UMyBondageLifeAccountSubsystem* Self = WeakThis.Get())
			{
				if (!bOk)
				{
					Self->RefreshOutfits(FString());
				}
			}
		});
}
void UMyBondageLifeAccountSubsystem::RefreshOutfitsForAccount(const FString& InAccount)
{
	if (InAccount.IsEmpty())
	{
		return;
	}

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString Account = InAccount;
	const FString Path = FString::Printf(TEXT("/users/%s/outfits"), *Account);

	SendFriendApiRequest(TEXT("GET"), Path, nullptr,
		[WeakThis, Account](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}

			TMap<int32, FString> Parsed;
			TMap<int32, TMap<int32, FString>> ColorResult;
			const TArray<TSharedPtr<FJsonValue>>* Equipped = nullptr;
			if (Json->TryGetArrayField(TEXT("equipped"), Equipped) && Equipped)
			{
				for (const TSharedPtr<FJsonValue>& Value : *Equipped)
				{
					const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
					if (!Item.IsValid())
					{
						continue;
					}

					double SlotValue = 0.0;
					FString ItemId;
					if (Item->TryGetNumberField(TEXT("slot"), SlotValue) &&
						Item->TryGetStringField(TEXT("itemId"), ItemId) && !ItemId.IsEmpty())
					{
						const int32 ParsedSlot = FMath::Clamp(static_cast<int32>(SlotValue), 0, FMyBondageLifeOutfitCatalog::SlotCount - 1);
					Parsed.Add(ParsedSlot, ItemId);

					TMap<int32, FString> ParsedColors;
					ParseOutfitColors(Item, ParsedColors);
					UE_LOG(LogMyBondageLife, Log, TEXT("Outfit colors: slot=%d item=%s c1=%s c2=%s c3=%s"), ParsedSlot, *ItemId, ParsedColors.Contains(1) ? *ParsedColors[1] : TEXT("-"), ParsedColors.Contains(2) ? *ParsedColors[2] : TEXT("-"), ParsedColors.Contains(3) ? *ParsedColors[3] : TEXT("-"));
					ColorResult.Add(ParsedSlot, ParsedColors);
					}
				}
			}

			if (Parsed.Num() == 0 && Json.IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* RawEquipped = nullptr;
				const int32 RawCount = (Json->TryGetArrayField(TEXT("equipped"), RawEquipped) && RawEquipped) ? RawEquipped->Num() : -1;
				UE_LOG(LogMyBondageLife, Warning, TEXT("Outfit fetch diag: %s equippedRaw=%d"), *Account, RawCount);
			}
			UE_LOG(LogMyBondageLife, Log, TEXT("Outfit: fetched %d item(s) for '%s'."), Parsed.Num(), *Account);

			Self->OtherOutfits.Add(Account, Parsed);
			Self->OtherOutfitColors.Add(Account, ColorResult);
			Self->OnAccountOutfitsChanged.Broadcast(Account);
		});
}

TMap<int32, FString> UMyBondageLifeAccountSubsystem::GetOutfitsForAccount(const FString& InAccount) const
{
	if (const TMap<int32, FString>* Found = OtherOutfits.Find(InAccount))
	{
		return *Found;
	}
	return TMap<int32, FString>();
}

void UMyBondageLifeAccountSubsystem::RefreshHandItem(const FString& InAccount)
{
	const bool bOwn = InAccount.IsEmpty() || InAccount.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : InAccount;
	if (Target.IsEmpty())
	{
		return;
	}

	const FString Path = FString::Printf(TEXT("/users/%s/hand-item"), *FGenericPlatformHttp::UrlEncode(Target));
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString RequestedAccount = InAccount;
	SendFriendApiRequest(TEXT("GET"), Path, nullptr,
		[WeakThis, bOwn, RequestedAccount](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}

			FString Parsed;
			Json->TryGetStringField(TEXT("itemId"), Parsed);
			if (bOwn)
			{
				const bool bChanged = Self->EquippedHandItem != Parsed;
				Self->EquippedHandItem = Parsed;
				if (bChanged)
				{
					Self->OnHandItemChanged.Broadcast();
				}
				// Client-side fallback for servers that have not yet implemented
				// authority-side clearing when the hands become restrained.
				if (!Parsed.IsEmpty() && Self->HasEquippedArmRestraint())
				{
					Self->UnequipHandItem();
				}
			}
			else
			{
				Self->OtherHandItems.Add(RequestedAccount, Parsed);
				if (Self->ViewedAccount.Equals(RequestedAccount, ESearchCase::IgnoreCase))
				{
					Self->ViewedHandItem = Parsed;
				}
				Self->OnAccountHandItemChanged.Broadcast(RequestedAccount);
			}
		});
}

FString UMyBondageLifeAccountSubsystem::GetHandItemForAccount(const FString& InAccount) const
{
	if (InAccount.IsEmpty() || InAccount.Equals(AccountName, ESearchCase::IgnoreCase))
	{
		return EquippedHandItem;
	}
	if (const FString* Found = OtherHandItems.Find(InAccount))
	{
		return *Found;
	}
	return FString();
}

void UMyBondageLifeAccountSubsystem::EquipHandItem(const FString& ItemId)
{
	if (ItemId.IsEmpty())
	{
		UnequipHandItem();
		return;
	}
	if (!FMyBondageLifeHandItemCatalog::Find(FName(*ItemId)))
	{
		OnSystemChatMessage.Broadcast(TEXT("\u8BF7\u6C42\u4E2D\u7684\u624B\u6301\u7269\u54C1\u4E0D\u5B58\u5728\u3002"));
		return;
	}
	if (HasEquippedArmRestraint())
	{
		OnSystemChatMessage.Broadcast(TEXT("\u53CC\u624B\u88AB\u62D8\u675F\u65F6\u65E0\u6CD5\u4F7F\u7528\u624B\u6301\u7269\u54C1\u3002"));
		return;
	}
	if (EquippedHandItem == ItemId)
	{
		return;
	}

	EquippedHandItem = ItemId;
	OnHandItemChanged.Broadcast();

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("itemId"), ItemId);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("PUT"), TEXT("/users/me/hand-item"), Body,
		[WeakThis, ItemId](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("HandItem: equip %s failed (%d)."), *ItemId, StatusCode);
				Self->RefreshHandItem();
			}
		});
}

void UMyBondageLifeAccountSubsystem::UnequipHandItem()
{
	if (EquippedHandItem.IsEmpty())
	{
		return;
	}

	EquippedHandItem.Reset();
	OnHandItemChanged.Broadcast();

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("DELETE"), TEXT("/users/me/hand-item"), nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (Self && !bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("HandItem: unequip failed (%d)."), StatusCode);
				Self->RefreshHandItem();
			}
		});
}

bool UMyBondageLifeAccountSubsystem::HasEquippedArmRestraint() const
{
	for (const TPair<int32, FString>& Pair : EquippedRestraints)
	{
		if (const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(FName(*Pair.Value)))
		{
			if (Item->bRestraintArm)
			{
				return true;
			}
		}
	}
	return false;
}

void UMyBondageLifeAccountSubsystem::RequestUpdateSkin(int32 NewSkinId)
{
	const int32 ClampedId = FMath::Clamp(NewSkinId, 1, 64);

	// 先本地生效：文字与材质必须同时变，不能等服务器回包。
	SkinId = ClampedId;
	OnSkinChanged.Broadcast(ClampedId);

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("skinId"), ClampedId);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	QueueBodyRequest(TEXT("PATCH"), TEXT("/users/me"), Body,
		[WeakThis, ClampedId](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Skin: update rejected (%d)."), StatusCode);
				return;
			}

			Self->SkinId = ClampedId;
			Self->OnSkinChanged.Broadcast(ClampedId);
		});
}

// ---------------------------------------------------------------------------
// Difficulty & safeword
// ---------------------------------------------------------------------------

FString UMyBondageLifeAccountSubsystem::GetDifficultyCooldownText() const
{
	if (DifficultyCooldownSeconds <= 0)
	{
		return FString();
	}

	const int32 Days = DifficultyCooldownSeconds / 86400;
	const int32 Hours = (DifficultyCooldownSeconds % 86400) / 3600;
	if (Days > 0)
	{
		return FString::Printf(TEXT("%d天%d小时"), Days, Hours);
	}
	return FString::Printf(TEXT("%d小时"), FMath::Max(Hours, 1));
}

void UMyBondageLifeAccountSubsystem::RequestSetDifficulty(const FString& NewDifficulty)
{
	const FString Target = NewDifficulty.Equals(TEXT("extreme"), ESearchCase::IgnoreCase)
		? FString(TEXT("extreme"))
		: FString(TEXT("normal"));

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("difficulty"), Target);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("PATCH"), TEXT("/users/me/difficulty"), Body,
		[WeakThis, Target](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (!bOk || !Json.IsValid())
			{
				FString Code;
				if (Json.IsValid())
				{
					const TSharedPtr<FJsonObject>* ErrorObject = nullptr;
					if (Json->TryGetObjectField(TEXT("error"), ErrorObject) && ErrorObject)
					{
						(*ErrorObject)->TryGetStringField(TEXT("code"), Code);
					}
				}
				UE_LOG(LogMyBondageLife, Warning, TEXT("Difficulty: switch failed (%d) %s."), StatusCode, *Code);
				Self->OnSystemChatMessage.Broadcast(Code == TEXT("DIFFICULTY_COOLDOWN")
					? FString(TEXT("难度冷却中，暂时无法切换为通常"))
					: FString(TEXT("难度切换失败")));
				return;
			}

			Self->Difficulty = Target;
			double LockedValue = 0.0;
			double CooldownValue = 0.0;
			Self->bCanChangeDifficulty = true;
			if (Json->TryGetBoolField(TEXT("canChangeDifficulty"), Self->bCanChangeDifficulty) == false)
			{
				Self->bCanChangeDifficulty = Target != TEXT("extreme");
			}
			Json->TryGetNumberField(TEXT("difficultyCooldownSeconds"), CooldownValue);
			Self->DifficultyCooldownSeconds = FMath::Max(0, static_cast<int32>(CooldownValue));
			double SafewordCooldown = 0.0;
			if (Json->TryGetNumberField(TEXT("safewordCooldownSeconds"), SafewordCooldown))
			{
				Self->SafewordCooldownSeconds = FMath::Max(0, static_cast<int32>(SafewordCooldown));
				Self->SafewordCooldownEndSeconds = FPlatformTime::Seconds() + Self->SafewordCooldownSeconds;
			}
			else if (Target.Equals(TEXT("normal"), ESearchCase::IgnoreCase))
			{
				Self->SafewordCooldownSeconds = 0;
				Self->SafewordCooldownEndSeconds = 0.0;
			}

			Self->OnDifficultyChanged.Broadcast(Self->Difficulty);
		});
}

void UMyBondageLifeAccountSubsystem::RequestSafeword()
{
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), TEXT("/safeword"), nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (!bOk)
			{
				FString Code;
				FString ErrorMessage;
				double RetrySeconds = 0.0;
				if (Json.IsValid())
				{
					const TSharedPtr<FJsonObject>* ErrorObject = nullptr;
					if (Json->TryGetObjectField(TEXT("error"), ErrorObject) && ErrorObject)
					{
						(*ErrorObject)->TryGetStringField(TEXT("code"), Code);
						(*ErrorObject)->TryGetStringField(TEXT("message"), ErrorMessage);
						(*ErrorObject)->TryGetNumberField(TEXT("retryAfterSeconds"), RetrySeconds);
					}
				}

				if (Code == TEXT("SAFEWORD_COOLDOWN"))
				{
					if (RetrySeconds > 0.0)
					{
						Self->SafewordCooldownSeconds = static_cast<int32>(RetrySeconds);
						Self->SafewordCooldownEndSeconds = FPlatformTime::Seconds() + Self->SafewordCooldownSeconds;
					}
					Self->OnSystemChatMessage.Broadcast(ErrorMessage.IsEmpty()
						? FString(TEXT("安全词冷却中"))
						: ErrorMessage);
				}
				else
				{
					Self->OnSystemChatMessage.Broadcast(FString::Printf(TEXT("安全词使用失败 (%d)"), StatusCode));
				}
				return;
			}

			if (Json.IsValid())
			{
				double NewCooldown = 0.0;
				if (Json->TryGetNumberField(TEXT("safewordCooldownSeconds"), NewCooldown))
				{
					Self->SafewordCooldownSeconds = FMath::Max(0, static_cast<int32>(NewCooldown));
					Self->SafewordCooldownEndSeconds = FPlatformTime::Seconds() + Self->SafewordCooldownSeconds;
				}
			}

			Self->ClearOwnActiveRules();
			// 服务端已经清空拘束/家具并广播消息，这里刷新本地状态。
			Self->RefreshRestraints();

			// 安全词同时解除家具占用与锁：立即重拉，让被锁玩家马上脱出。
			if (!Self->FurnitureHostAccount.IsEmpty())
			{
				Self->RefreshFurnitureState(Self->FurnitureHostAccount);
			}
			else
			{
				UE_LOG(LogMyBondageLife, Log, TEXT("Furniture: fetched host=%s count=%d"), *Self->FurnitureHostAccount, Self->FurnitureStates.Num());

			Self->OnFurnitureChanged.Broadcast();
			}
		});
}

// ---------------------------------------------------------------------------
// Outfit colours
// ---------------------------------------------------------------------------

namespace
{
	/** Reads the "colors" object of one equipped entry. */
	void ParseOutfitColors(const TSharedPtr<FJsonObject>& Item, TMap<int32, FString>& OutColors)
	{
		const TSharedPtr<FJsonObject>* ColorsObject = nullptr;
		if (!Item.IsValid() || !Item->TryGetObjectField(TEXT("colors"), ColorsObject) || !ColorsObject)
		{
			return;
		}

		for (int32 Channel = 1; Channel <= 3; ++Channel)
		{
			FString Value;
			if ((*ColorsObject)->TryGetStringField(FString::FromInt(Channel), Value) && !Value.IsEmpty())
			{
				OutColors.Add(Channel, Value);
			}
		}
	}
}

void UMyBondageLifeAccountSubsystem::SetOutfitColor(int32 Slot, int32 Channel, const FString& HexColor, const FString& Owner)
{
	if (Slot < 0 || Slot >= FMyBondageLifeOutfitCatalog::SlotCount || Channel < 1 || Channel > 3)
	{
		return;
	}

	const bool bOwn = Owner.IsEmpty() || Owner.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : Owner;

	if (bOwn)
	{
		OwnOutfitColors.FindOrAdd(Slot).Add(Channel, HexColor);
	}
	else
	{
		OtherOutfitColors.FindOrAdd(Target).FindOrAdd(Slot).Add(Channel, HexColor);
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("channel"), Channel);
	if (HexColor.IsEmpty())
	{
		Body->SetField(TEXT("color"), MakeShared<FJsonValueNull>());
	}
	else
	{
		Body->SetStringField(TEXT("color"), HexColor.ToUpper());
	}

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	if (bOwn)
	{
		++PendingOutfitColorWrites;
	}
	const FString Path = FString::Printf(TEXT("/users/%s/outfits/%d/colors"), *Target, Slot);
	SendFriendApiRequest(TEXT("PUT"), Path, Body,
		[WeakThis, Slot, Path, bOwn](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Outfit colors: save failed slot=%d status=%d path=%s"), Slot, StatusCode, *Path);
			}
			if (Self && bOwn)
			{
				Self->FinishOutfitColorWrite();
			}
		});
}

TMap<int32, FString> UMyBondageLifeAccountSubsystem::GetOutfitColors(int32 Slot) const
{
	if (const TMap<int32, FString>* Found = OwnOutfitColors.Find(Slot))
	{
		return *Found;
	}
	return TMap<int32, FString>();
}

TMap<int32, TMap<int32, FString>> UMyBondageLifeAccountSubsystem::GetOutfitColorsForAccount(const FString& InAccount) const
{
	if (const TMap<int32, TMap<int32, FString>>* Found = OtherOutfitColors.Find(InAccount))
	{
		return *Found;
	}
	return TMap<int32, TMap<int32, FString>>();
}

void UMyBondageLifeAccountSubsystem::SetRestraintColor(int32 Slot, int32 Channel, const FString& HexColor, const FString& Owner)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount || Channel < 1 || Channel > 3)
	{
		return;
	}

	const bool bOwn = Owner.IsEmpty() || Owner.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : Owner;
	OwnRestraintColors.FindOrAdd(Slot).Add(Channel, HexColor);

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("channel"), Channel);
	if (HexColor.IsEmpty())
	{
		Body->SetField(TEXT("color"), MakeShared<FJsonValueNull>());
	}
	else
	{
		Body->SetStringField(TEXT("color"), HexColor.ToUpper());
	}

	const FString Path = FString::Printf(TEXT("/users/%s/restraints/%d/colors"), *Target, Slot);
	SendFriendApiRequest(TEXT("PUT"), Path, Body,
		[](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Restraint colors: save failed (%d)."), StatusCode);
			}
		});
}

TMap<int32, FString> UMyBondageLifeAccountSubsystem::GetRestraintColors(int32 Slot) const
{
	if (const TMap<int32, FString>* Found = OwnRestraintColors.Find(Slot))
	{
		return *Found;
	}
	return TMap<int32, FString>();
}

void UMyBondageLifeAccountSubsystem::BroadcastEmote(const FString& EmoteId, const FString& EmoteName)
{
	if (EmoteName.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("emoteId"), EmoteId);
	Body->SetStringField(TEXT("emoteName"), EmoteName);

	SendFriendApiRequest(TEXT("POST"), TEXT("/emotes/broadcast"), Body,
		[](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Emote: broadcast failed (%d)."), StatusCode);
			}
		});
}
void UMyBondageLifeAccountSubsystem::ClearOwnActiveRules()
{
	++OwnRuleRefreshRevision;
	EnabledRules.Reset();
	RuleDetailJson.Reset();
	OnRulesChanged.Broadcast();
}

void UMyBondageLifeAccountSubsystem::RefreshRules(const FString& InAccount)
{
	const bool bOwn = InAccount.IsEmpty() || InAccount.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : InAccount;
	const FString Path = FString::Printf(TEXT("/users/%s/rules"), *Target);

	SendFriendApiRequest(TEXT("GET"), Path, nullptr,
		[this, Revision = ++OwnRuleRefreshRevision](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			if (Revision != OwnRuleRefreshRevision)
			{
				return;
			}
			if (!bOk || !Json.IsValid())
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Rules: fetch failed (%d)."), StatusCode);
				return;
			}

			bool bServerHasMaster = false;
			Json->TryGetBoolField(TEXT("hasMaster"), bServerHasMaster);
			if (ViewedRulesAccount.IsEmpty() || ViewedRulesAccount.Equals(AccountName, ESearchCase::IgnoreCase))
			{
				bHasMasterAccount = bServerHasMaster;
				Json->TryGetBoolField(TEXT("canEdit"), bRulesCanEdit);
			}

			EnabledRules.Reset();
			RuleDetailJson.Reset();

			const TArray<TSharedPtr<FJsonValue>>* Rules = nullptr;
			if (Json->TryGetArrayField(TEXT("rules"), Rules) && Rules)
			{
				for (const TSharedPtr<FJsonValue>& Value : *Rules)
				{
					const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
					if (!Item.IsValid())
					{
						continue;
					}

					FString RuleId;
					if (!Item->TryGetStringField(TEXT("ruleId"), RuleId) || RuleId.IsEmpty())
					{
						continue;
					}

					bool bEnabled = false;
					Item->TryGetBoolField(TEXT("enabled"), bEnabled);
					if (bEnabled && bServerHasMaster)
					{
						EnabledRules.Add(RuleId);
					}

					const TSharedPtr<FJsonObject>* Detail = nullptr;
					if (Item->TryGetObjectField(TEXT("detail"), Detail) && Detail && Detail->IsValid())
					{
						FString DetailString;
						const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&DetailString);
						FJsonSerializer::Serialize(Detail->ToSharedRef(), Writer);
						RuleDetailJson.Add(RuleId, DetailString);

					}
				}
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Rules: hasMaster=%d canEdit=%d enabled=%d"),
				bHasMaster ? 1 : 0, bRulesCanEdit ? 1 : 0, EnabledRules.Num());

			OnRulesChanged.Broadcast();
		});
}

void UMyBondageLifeAccountSubsystem::SetRule(const FString& InAccount, const FString& RuleId, bool bEnabled, const FString& DetailJson)
{
	if (RuleId.IsEmpty())
	{
		return;
	}

	const bool bOwn = InAccount.IsEmpty() || InAccount.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : InAccount;

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetBoolField(TEXT("enabled"), bEnabled);
	if (!DetailJson.IsEmpty())
	{
		TSharedPtr<FJsonObject> Detail;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(DetailJson);
		if (FJsonSerializer::Deserialize(Reader, Detail) && Detail.IsValid())
		{
			Body->SetObjectField(TEXT("detail"), Detail);
		}
	}

	const FString Path = FString::Printf(TEXT("/users/%s/rules/%s"), *Target, *RuleId);
	SendFriendApiRequest(TEXT("PUT"), Path, Body,
		[this, RuleId, InAccount, bOwn](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Rules: save '%s' failed (%d)."), *RuleId, StatusCode);
				OnRulesChanged.Broadcast();
				return;
			}
			const FString AccountToRefresh = bOwn ? AccountName : InAccount;
			if (bOwn)
			{
				RefreshRules();
			}
			if (ViewedRulesAccount.Equals(AccountToRefresh, ESearchCase::IgnoreCase))
			{
				RefreshRulesFor(AccountToRefresh, {});
			}
		});
}

FString UMyBondageLifeAccountSubsystem::GetRuleDetail(const FString& RuleId) const
{
	if (const FString* Found = RuleDetailJson.Find(RuleId))
	{
		return *Found;
	}
	return FString();
}
void UMyBondageLifeAccountSubsystem::RefreshRulesFor(const FString& InAccount, TFunction<void(bool bOk)> OnDone)
{
	const bool bOwn = InAccount.IsEmpty() || InAccount.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : InAccount;
	const FString Path = FString::Printf(TEXT("/users/%s/rules"), *Target);

	const FString ViewAccount = bOwn ? AccountName : InAccount;
	if (!ViewedRulesAccount.Equals(ViewAccount, ESearchCase::IgnoreCase))
	{
		ViewedRulesAccount = ViewAccount;
		ViewedEnabledRules.Reset();
		ViewedRuleDetailJson.Reset();
		bHasMasterAccount = false;
		bRulesCanEdit = false;
	}

	SendFriendApiRequest(TEXT("GET"), Path, nullptr,
		[this, Target, Revision = ++ViewedRuleRefreshRevision, OnDone = MoveTemp(OnDone)](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			if (Revision != ViewedRuleRefreshRevision)
			{
				return;
			}
			if (!bOk || !Json.IsValid())
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Rules: fetch failed (%d)."), StatusCode);

				// 拉不到就当作无主人/无权限，避免沿用上一个账号的状态。
				bHasMasterAccount = false;
				bRulesCanEdit = false;
				ViewedEnabledRules.Reset();
				ViewedRuleDetailJson.Reset();
				OnRulesChanged.Broadcast();
				if (OnDone) { OnDone(false); }
				return;
			}

			bool bServerHasMaster = false;
			Json->TryGetBoolField(TEXT("hasMaster"), bServerHasMaster);
			bHasMasterAccount = bServerHasMaster;
			Json->TryGetBoolField(TEXT("canEdit"), bRulesCanEdit);

			ViewedEnabledRules.Reset();
			ViewedRuleDetailJson.Reset();

			const TArray<TSharedPtr<FJsonValue>>* Rules = nullptr;
			if (Json->TryGetArrayField(TEXT("rules"), Rules) && Rules)
			{
				for (const TSharedPtr<FJsonValue>& Value : *Rules)
				{
					const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
					if (!Item.IsValid())
					{
						continue;
					}

					FString RuleId;
					if (!Item->TryGetStringField(TEXT("ruleId"), RuleId) || RuleId.IsEmpty())
					{
						continue;
					}

					bool bEnabled = false;
					Item->TryGetBoolField(TEXT("enabled"), bEnabled);
					if (bEnabled && bServerHasMaster)
					{
						ViewedEnabledRules.Add(RuleId);
					}

					// 缓存 detail（细节面板回显用）
					const TSharedPtr<FJsonObject>* DetailObject = nullptr;
					if (Item->TryGetObjectField(TEXT("detail"), DetailObject) && DetailObject && DetailObject->IsValid())
					{
						FString DetailString;
						const TSharedRef<TJsonWriter<>> DetailWriter = TJsonWriterFactory<>::Create(&DetailString);
						FJsonSerializer::Serialize(DetailObject->ToSharedRef(), DetailWriter);
						ViewedRuleDetailJson.Add(RuleId, DetailString);
					}
				}
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Rules: hasMaster=%d canEdit=%d enabled=%d (target=%s)"),
				bHasMasterAccount ? 1 : 0, bRulesCanEdit ? 1 : 0, EnabledRules.Num(), *Target);

			OnRulesChanged.Broadcast();
			if (OnDone) { OnDone(true); }
		});
}

void UMyBondageLifeAccountSubsystem::BroadcastSystemText(const FString& Text, const FString& EmoteId)
{
	if (Text.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("emoteId"), EmoteId);
	Body->SetStringField(TEXT("emoteName"), Text);
	Body->SetStringField(TEXT("text"), Text);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), TEXT("/emotes/broadcast"), Body,
		[WeakThis, Text, EmoteId](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (bOk)
			{
				return;
			}

			// 400 = 服务端还没支持 text 字段：退回原始格式，至少保证广播成功。
			if (StatusCode == 400)
			{
				TSharedPtr<FJsonObject> Fallback = MakeShared<FJsonObject>();
				Fallback->SetStringField(TEXT("emoteId"), EmoteId);
				Fallback->SetStringField(TEXT("emoteName"), Text);
				Self->SendFriendApiRequest(TEXT("POST"), TEXT("/emotes/broadcast"), Fallback,
					[](bool, int32 Code, const TSharedPtr<FJsonObject>&)
					{
						if (Code >= 400)
						{
							UE_LOG(LogMyBondageLife, Warning, TEXT("Emote: system broadcast fallback failed (%d)."), Code);
						}
					});
				return;
			}

			UE_LOG(LogMyBondageLife, Warning, TEXT("Emote: system broadcast failed (%d)."), StatusCode);
		});
}
bool UMyBondageLifeAccountSubsystem::GetRuleDetailStruct(const FString& RuleId, FMyBondageLifeRuleDetail& Out) const
{
	Out = FMyBondageLifeRuleDetail();

	const FString* JsonText = RuleDetailJson.Find(RuleId);
	if (!JsonText || JsonText->IsEmpty())
	{
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(*JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return false;
	}

	double VersionValue = 1.0;
	if (Root->TryGetNumberField(TEXT("v"), VersionValue))
	{
		Out.Version = static_cast<int32>(VersionValue);
	}

	const TArray<TSharedPtr<FJsonValue>>* IntArray = nullptr;
	if (Root->TryGetArrayField(TEXT("ints"), IntArray) && IntArray)
	{
		for (const TSharedPtr<FJsonValue>& Value : *IntArray)
		{
			Out.Ints.Add(static_cast<int32>(Value->AsNumber()));
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* StringArray = nullptr;
	if (Root->TryGetArrayField(TEXT("strings"), StringArray) && StringArray)
	{
		for (const TSharedPtr<FJsonValue>& Value : *StringArray)
		{
			Out.Strings.Add(Value->AsString());
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* BoolArray = nullptr;
	if (Root->TryGetArrayField(TEXT("bools"), BoolArray) && BoolArray)
	{
		for (const TSharedPtr<FJsonValue>& Value : *BoolArray)
		{
			Out.Bools.Add(Value->AsBool());
		}
	}

	return true;
}

void UMyBondageLifeAccountSubsystem::SetRuleDetail(const FString& InAccount, const FString& RuleId, const FMyBondageLifeRuleDetail& Detail)
{
	TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("v"), Detail.Version);

	TArray<TSharedPtr<FJsonValue>> IntArray;
	for (int32 Value : Detail.Ints) { IntArray.Add(MakeShared<FJsonValueNumber>(Value)); }
	Root->SetArrayField(TEXT("ints"), IntArray);

	TArray<TSharedPtr<FJsonValue>> StringArray;
	for (const FString& Value : Detail.Strings) { StringArray.Add(MakeShared<FJsonValueString>(Value)); }
	Root->SetArrayField(TEXT("strings"), StringArray);

	TArray<TSharedPtr<FJsonValue>> BoolArray;
	for (bool Value : Detail.Bools) { BoolArray.Add(MakeShared<FJsonValueBoolean>(Value)); }
	Root->SetArrayField(TEXT("bools"), BoolArray);

	FString Serialized;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Serialized);
	FJsonSerializer::Serialize(Root.ToSharedRef(), Writer);

	SetRule(InAccount, RuleId, true, Serialized);
}

FString UMyBondageLifeAccountSubsystem::GetOwnUid() const
{
	FMyBondageLifeUserProfile Profile;
	if (!AccountName.IsEmpty() && GetUserProfile(AccountName, Profile))
	{
		return Profile.Uid;
	}
	return FString();
}

bool UMyBondageLifeAccountSubsystem::GetRuleDetailStructViewed(const FString& RuleId, FMyBondageLifeRuleDetail& Out) const
{
	Out = FMyBondageLifeRuleDetail();

	const FString* JsonText = ViewedRuleDetailJson.Find(RuleId);
	if (!JsonText || JsonText->IsEmpty())
	{
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(*JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return false;
	}

	double VersionValue = 1.0;
	if (Root->TryGetNumberField(TEXT("v"), VersionValue))
	{
		Out.Version = static_cast<int32>(VersionValue);
	}

	const TArray<TSharedPtr<FJsonValue>>* IntArray = nullptr;
	if (Root->TryGetArrayField(TEXT("ints"), IntArray) && IntArray)
	{
		for (const TSharedPtr<FJsonValue>& Value : *IntArray)
		{
			Out.Ints.Add(static_cast<int32>(Value->AsNumber()));
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* StringArray = nullptr;
	if (Root->TryGetArrayField(TEXT("strings"), StringArray) && StringArray)
	{
		for (const TSharedPtr<FJsonValue>& Value : *StringArray)
		{
			Out.Strings.Add(Value->AsString());
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* BoolArray = nullptr;
	if (Root->TryGetArrayField(TEXT("bools"), BoolArray) && BoolArray)
	{
		for (const TSharedPtr<FJsonValue>& Value : *BoolArray)
		{
			Out.Bools.Add(Value->AsBool());
		}
	}

	return true;
}

// ---------------------------------------------------------------------------
// Romance
// ---------------------------------------------------------------------------

namespace
{
	FString RomanceErrorCode(const TSharedPtr<FJsonObject>& Json)
	{
		if (!Json.IsValid())
		{
			return FString();
		}

		const TSharedPtr<FJsonObject>* Error = nullptr;
		if (Json->TryGetObjectField(TEXT("error"), Error) && Error && Error->IsValid())
		{
			FString Code;
			(*Error)->TryGetStringField(TEXT("code"), Code);
			return Code;
		}
		return FString();
	}
}

void UMyBondageLifeAccountSubsystem::RequestRomance(const FString& TargetAccount)
{
	if (TargetAccount.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("targetAccount"), TargetAccount);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), TEXT("/romance/request"), Body,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (!bOk)
			{
				Self->OnRomanceActionFailed.Broadcast(RomanceErrorCode(Json), FString());
				return;
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Romance: lover request sent."));
		});
}

void UMyBondageLifeAccountSubsystem::RequestMarriage(const FString& TargetAccount)
{
	if (TargetAccount.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("targetAccount"), TargetAccount);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), TEXT("/romance/marry"), Body,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (!bOk)
			{
				Self->OnRomanceActionFailed.Broadcast(RomanceErrorCode(Json), FString());
				return;
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Romance: marriage request sent."));
		});
}

void UMyBondageLifeAccountSubsystem::RespondToRomanceRequest(const FString& RequestId, bool bAccept)
{
	if (RequestId.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetBoolField(TEXT("accept"), bAccept);

	const FString Path = FString::Printf(TEXT("/romance/requests/%s/respond"), *RequestId);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), Path, Body,
		[WeakThis, RequestId](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (!bOk)
			{
				Self->OnRomanceActionFailed.Broadcast(RomanceErrorCode(Json), FString());
				return;
			}

			FString Info;
			if (Self->RomanceRequestInfo.RemoveAndCopyValue(RequestId, Info))
			{
				FString Name = Info;
			FString Kind;
				Info.Split(TEXT("|"), &Name, &Kind);
			const FString Notice = Kind.Equals(TEXT("marriage"))
				? FString::Printf(TEXT("已同意[%s]的结婚邀请"), *Name)
				: FString::Printf(TEXT("已同意[%s]的恋人申请"), *Name);
			Self->OnSystemChatMessage.Broadcast(Notice);
			}

		Self->RefreshRomances();
		Self->RefreshFriendsFromServer();
		});
}

void UMyBondageLifeAccountSubsystem::RefreshRomances(const FString& InAccount)
{
	const bool bOwn = InAccount.IsEmpty() || InAccount.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : InAccount;
	const FString Path = FString::Printf(TEXT("/users/%s/romances"), *Target);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("GET"), Path, nullptr,
		[WeakThis, bOwn](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}

			const TArray<TSharedPtr<FJsonValue>>* RomanceArray = nullptr;
			if (!Json->TryGetArrayField(TEXT("romances"), RomanceArray) || !RomanceArray)
			{
				return;
			}

			TArray<FMyBondageLifeRomanceEntry> Parsed;
			for (const TSharedPtr<FJsonValue>& Value : *RomanceArray)
			{
				const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
				if (!Item.IsValid())
				{
					continue;
				}

				FMyBondageLifeRomanceEntry Entry;
				Item->TryGetStringField(TEXT("account"), Entry.Account);
				Item->TryGetStringField(TEXT("characterName"), Entry.CharacterName);
				Item->TryGetStringField(TEXT("stage"), Entry.Stage);
				Entry.LoverSince = ParseIsoField(Item, TEXT("loverSince"));
				Entry.MarriedAt = ParseIsoField(Item, TEXT("marriedAt"));
				Item->TryGetBoolField(TEXT("canMarry"), Entry.bCanMarry);
				Entry.MarryAvailableAt = ParseIsoField(Item, TEXT("marryAvailableAt"));
				Parsed.Add(Entry);
			}

			if (bOwn)
			{
				Self->OwnRomances = Parsed;
			}
			else
			{
				Self->ViewedRomances = Parsed;
			}
			Self->OnRomancesChanged.Broadcast();
		});
}

bool UMyBondageLifeAccountSubsystem::HasTractionFollower(const FString& TargetAccount) const
{
	return TractionFollowers.ContainsByPredicate([&TargetAccount](const FString& Follower)
	{
		return Follower.Equals(TargetAccount, ESearchCase::IgnoreCase);
	});
}

void UMyBondageLifeAccountSubsystem::StartTraction(const FString& TargetAccount, TFunction<void()> OnStarted)
{
	if (TargetAccount.IsEmpty() || !CanStartTraction())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("targetAccount"), TargetAccount);

	bTractionStartPending = true;
	OnTractionChanged.Broadcast();
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), TEXT("/traction/start"), Body,
		[WeakThis, TargetAccount, OnStarted = MoveTemp(OnStarted)](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self) return;
			Self->bTractionStartPending = false;
			if (!bOk)
			{
				Self->OnTractionChanged.Broadcast();
				Self->OnTractionFailed.Broadcast(RomanceErrorCode(Json), FString());
				Self->RefreshTractionState();
				return;
			}
			if (!Self->HasTractionFollower(TargetAccount))
			{
				Self->TractionFollowers.Add(TargetAccount);
			}
			Self->AppliedTractionRequestSequence = Self->TractionRequestSequence;
			Self->OnTractionChanged.Broadcast();
			if (OnStarted)
			{
				OnStarted();
			}
			Self->RefreshTractionState();
		});
}

void UMyBondageLifeAccountSubsystem::StopTraction(const FString& TargetAccount)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("targetAccount"), TargetAccount);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), TEXT("/traction/stop"), Body,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self) return;
			if (!bOk)
			{
				Self->OnTractionFailed.Broadcast(RomanceErrorCode(Json), FString());
				return;
			}
			Self->RefreshTractionState();
		});
}

void UMyBondageLifeAccountSubsystem::RefreshTractionState()
{
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const uint64 Sequence = ++TractionRequestSequence;
	SendFriendApiRequest(TEXT("GET"), TEXT("/traction/state"), nullptr,
		[WeakThis, Sequence](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid() || Sequence <= Self->AppliedTractionRequestSequence)
			{
				return;
			}
			Self->AppliedTractionRequestSequence = Sequence;

			Self->TractionFollowers.Reset();
			Self->TractionLeader.Reset();

			const TArray<TSharedPtr<FJsonValue>>* AsLeader = nullptr;
			if (Json->TryGetArrayField(TEXT("asLeader"), AsLeader) && AsLeader)
			{
				for (const TSharedPtr<FJsonValue>& V : *AsLeader)
				{
					const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
					FString Follower;
					if (O.IsValid() && O->TryGetStringField(TEXT("follower"), Follower))
					{
						Self->TractionFollowers.Add(Follower);
					}
				}
			}

			const TArray<TSharedPtr<FJsonValue>>* AsFollower = nullptr;
			if (Json->TryGetArrayField(TEXT("asFollower"), AsFollower) && AsFollower && AsFollower->Num() > 0)
			{
				const TSharedPtr<FJsonObject> O = (*AsFollower)[0].IsValid() ? (*AsFollower)[0]->AsObject() : nullptr;
				if (O.IsValid())
				{
					O->TryGetStringField(TEXT("leader"), Self->TractionLeader);
				}
			}

			Self->OnTractionChanged.Broadcast();
		});
}

// ---------------------------------------------------------------------------
// 固定式家具
// ---------------------------------------------------------------------------
void UMyBondageLifeAccountSubsystem::EnterFurnitureWithFollower(const FString& FurnitureId, const FString& HostAccount,
	const FString& TargetAccount, TFunction<void(bool)> OnDone)
{
	auto Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("hostAccount"), HostAccount);
	Body->SetStringField(TEXT("targetAccount"), TargetAccount);
	const FString Path = FString::Printf(TEXT("/furniture/%s/enter-with-follower"), *FurnitureId);
	const TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), Path, Body,
		[WeakThis, HostAccount, TargetAccount, OnDone = MoveTemp(OnDone)](bool bOk, int32, const TSharedPtr<FJsonObject>&)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			if (bOk)
			{
				Self->TractionFollowers.RemoveAll([&TargetAccount](const FString& Follower)
				{
					return Follower.Equals(TargetAccount, ESearchCase::IgnoreCase);
				});
				Self->AppliedTractionRequestSequence = Self->TractionRequestSequence;
				Self->OnTractionChanged.Broadcast();
			}
			Self->RefreshTractionState();
			Self->RefreshFurnitureState(HostAccount);
			OnDone(bOk);
		});
}

const FMyBondageLifeFurnitureState* UMyBondageLifeAccountSubsystem::FindFurniture(const FString& FurnitureId) const
{
	return FurnitureStates.FindByPredicate([&FurnitureId](const FMyBondageLifeFurnitureState& Item)
	{
		return Item.FurnitureId.Equals(FurnitureId, ESearchCase::IgnoreCase);
	});
}

void UMyBondageLifeAccountSubsystem::RefreshFurnitureState(const FString& HostAccount)
{
	if (HostAccount.IsEmpty())
	{
		return;
	}

	FurnitureHostAccount = HostAccount;
	const uint64 Sequence = ++FurnitureRequestSequence;
	const FString Path = FString::Printf(TEXT("/furniture/state?hostAccount=%s"), *HostAccount);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("GET"), Path, nullptr,
		[WeakThis, HostAccount, Sequence](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid() || Sequence <= Self->AppliedFurnitureRequestSequence
				|| !Self->FurnitureHostAccount.Equals(HostAccount, ESearchCase::IgnoreCase))
			{
				return;
			}

			Self->AppliedFurnitureRequestSequence = Sequence;
			Self->FurnitureStates.Reset();
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			if (Json->TryGetArrayField(TEXT("items"), Items) && Items)
			{
				for (const TSharedPtr<FJsonValue>& Value : *Items)
				{
					const TSharedPtr<FJsonObject> Object = Value.IsValid() ? Value->AsObject() : nullptr;
					if (!Object.IsValid())
					{
						continue;
					}

					FMyBondageLifeFurnitureState State;
					Object->TryGetStringField(TEXT("furnitureId"), State.FurnitureId);
					Object->TryGetStringField(TEXT("occupant"), State.Occupant);
					Object->TryGetStringField(TEXT("occupantName"), State.OccupantName);
					Object->TryGetStringField(TEXT("lockedBy"), State.LockedBy);
					Object->TryGetBoolField(TEXT("locked"), State.bLocked);
					State.HostAccount = Self->FurnitureHostAccount;
					Self->FurnitureStates.Add(State);
				}
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Furniture: fetched host=%s count=%d"), *Self->FurnitureHostAccount, Self->FurnitureStates.Num());

			Self->OnFurnitureChanged.Broadcast();
		});
}

void UMyBondageLifeAccountSubsystem::SetFurnitureOccupancy(const FString& FurnitureId, const FString& HostAccount,
	bool bEnter, TFunction<void(bool, const FString&)> OnDone)
{
	auto Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("hostAccount"), HostAccount);
	const FString Path = FString::Printf(TEXT("/furniture/%s/%s"), *FurnitureId, bEnter ? TEXT("enter") : TEXT("exit"));
	const TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), Path, Body,
		[WeakThis, HostAccount, FurnitureId, OnDone = MoveTemp(OnDone)](bool bOk, int32, const TSharedPtr<FJsonObject>& Json)
		{
			auto* Self = WeakThis.Get();
			if (!Self || !Self->FurnitureHostAccount.Equals(HostAccount, ESearchCase::IgnoreCase))
			{
				return;
			}
			if (bOk && Json)
			{
				FMyBondageLifeFurnitureState Confirmed;
				if (Json->TryGetStringField(TEXT("furnitureId"), Confirmed.FurnitureId)
					&& Confirmed.FurnitureId.Equals(FurnitureId, ESearchCase::IgnoreCase)
					&& Json->TryGetBoolField(TEXT("locked"), Confirmed.bLocked)
					&& (Json->TryGetStringField(TEXT("occupant"), Confirmed.Occupant)
						|| Json->HasTypedField<EJson::Null>(TEXT("occupant"))))
				{
					Confirmed.HostAccount = HostAccount;
					if (Confirmed.Occupant.Equals(Self->AccountName, ESearchCase::IgnoreCase))
					{
						Confirmed.OccupantName = Self->CharacterName;
					}
					auto* Row = Self->FurnitureStates.FindByPredicate([&FurnitureId](const FMyBondageLifeFurnitureState& Item)
					{
						return Item.FurnitureId.Equals(FurnitureId, ESearchCase::IgnoreCase);
					});
					if (Row) { *Row = MoveTemp(Confirmed); }
					else { Self->FurnitureStates.Add(MoveTemp(Confirmed)); }
					// A snapshot requested before this write completed can still contain the old occupant.
					Self->AppliedFurnitureRequestSequence = Self->FurnitureRequestSequence;
					Self->OnFurnitureChanged.Broadcast();
				}
			}
			const FString Error = bOk ? FString() : RomanceErrorCode(Json);
			OnDone(bOk, Error);
			Self->RefreshFurnitureState(HostAccount);
		});
}

void UMyBondageLifeAccountSubsystem::LockFurniture(const FString& FurnitureId, const FString& HostAccount)
{
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("hostAccount"), HostAccount);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString Path = FString::Printf(TEXT("/furniture/%s/lock"), *FurnitureId);
	SendFriendApiRequest(TEXT("POST"), Path, Body,
		[WeakThis, HostAccount](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self) { return; }
			if (!bOk)
			{
				Self->OnFurnitureFailed.Broadcast(RomanceErrorCode(Json), FString());
				return;
			}
			Self->RefreshFurnitureState(HostAccount);
		});
}

void UMyBondageLifeAccountSubsystem::UnlockFurniture(const FString& FurnitureId, const FString& HostAccount)
{
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("hostAccount"), HostAccount);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString Path = FString::Printf(TEXT("/furniture/%s/unlock"), *FurnitureId);
	SendFriendApiRequest(TEXT("POST"), Path, Body,
		[WeakThis, HostAccount](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self) { return; }
			if (!bOk)
			{
				Self->OnFurnitureFailed.Broadcast(RomanceErrorCode(Json), FString());
				return;
			}
			Self->RefreshFurnitureState(HostAccount);
		});
}
// ---------------------------------------------------------------------------
// 商店（第一期：拥有判定；购买接口第二期）
// ---------------------------------------------------------------------------
void UMyBondageLifeAccountSubsystem::RefreshShopOwnership()
{
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("GET"), TEXT("/shop/owned"), nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}

			Self->OwnedRestraintIds.Reset();
			Self->OwnedOutfitIds.Reset();

			auto ReadList = [Json](const TCHAR* Field, TSet<FString>& Out)
			{
				const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
				if (Json->TryGetArrayField(Field, Values) && Values)
				{
					for (const TSharedPtr<FJsonValue>& Value : *Values)
					{
						FString Id;
						if (Value.IsValid() && Value->TryGetString(Id) && !Id.IsEmpty())
						{
							Out.Add(Id);
						}
					}
				}
			};

			ReadList(TEXT("restraints"), Self->OwnedRestraintIds);
			ReadList(TEXT("outfits"), Self->OwnedOutfitIds);

			UE_LOG(LogMyBondageLife, Log, TEXT("Shop: owned restraints=%d outfits=%d"),
				Self->OwnedRestraintIds.Num(), Self->OwnedOutfitIds.Num());
			Self->OnShopChanged.Broadcast();
		});
}

bool UMyBondageLifeAccountSubsystem::OwnsRestraint(FName ItemId) const
{
	const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(ItemId);
	if (Item && Item->Price <= 0.0f && Item->Ticket <= 0 && !Item->bShowInOwn)
	{
		return true;   // 免费：初始拥有
	}
	return OwnedRestraintIds.Contains(ItemId.ToString());
}

bool UMyBondageLifeAccountSubsystem::OwnsOutfit(FName ItemId) const
{
	return OwnsOutfitForAccount(FString(), ItemId);
}

bool UMyBondageLifeAccountSubsystem::OwnsOutfitForAccount(const FString& Owner, FName ItemId) const
{
	const FMyBondageLifeOutfitItem* Item = FMyBondageLifeOutfitCatalog::Find(ItemId);
	if (Item && Item->Price <= 0.0f && Item->Ticket <= 0 && !Item->bShowInOwn)
	{
		return true;
	}
	const bool bSelf = Owner.IsEmpty() || Owner.Equals(AccountName, ESearchCase::IgnoreCase);
	const auto* Owned = bSelf ? &OwnedOutfitIds : TargetOwnedOutfits.Find(Owner.ToLower());
	return Owned && Owned->Contains(ItemId.ToString());
}

bool UMyBondageLifeAccountSubsystem::HasOutfitOwnershipForAccount(const FString& Owner) const
{
	return Owner.IsEmpty() || Owner.Equals(AccountName, ESearchCase::IgnoreCase)
		|| TargetOwnedOutfits.Contains(Owner.ToLower());
}

void UMyBondageLifeAccountSubsystem::RefreshOutfitOwnershipForAccount(const FString& Owner)
{
	if (Owner.IsEmpty() || Owner.Equals(AccountName, ESearchCase::IgnoreCase))
	{
		RefreshShopOwnership();
		return;
	}
	const FString Key = Owner.ToLower();
	if (PendingTargetOwnership.Contains(Key)) { return; }
	const uint64 Sequence = ++TargetOwnershipSequence;
	PendingTargetOwnership.Add(Key, Sequence);
	SendFriendApiRequest(TEXT("GET"), FString::Printf(TEXT("/users/%s/shop/owned"), *FGenericPlatformHttp::UrlEncode(Owner)),
		nullptr, [this, Key, Owner, Sequence](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			const uint64* ActiveRequest = PendingTargetOwnership.Find(Key);
			if (!ActiveRequest || *ActiveRequest != Sequence) { return; }
			PendingTargetOwnership.Remove(Key);

			FString ReturnedAccount;
			const TArray<TSharedPtr<FJsonValue>>* OutfitIds = nullptr;
			if (!bOk || !Json || !Json->TryGetStringField(TEXT("account"), ReturnedAccount) ||
				!ReturnedAccount.Equals(Owner, ESearchCase::IgnoreCase) ||
				!Json->TryGetArrayField(TEXT("outfits"), OutfitIds) || !OutfitIds)
			{
				if ((Status == 401 || Status == 403 || Status == 404) && TargetOwnedOutfits.Remove(Key) > 0)
				{
					OnTargetOutfitOwnershipChanged.Broadcast(Owner);
				}
				return;
			}

			TSet<FString> Owned;
			for (const auto& Value : *OutfitIds)
			{
				FString Id;
				if (!Value || !Value->TryGetString(Id) || Id.IsEmpty()) { return; }
				Owned.Add(MoveTemp(Id));
			}
			const auto* Cached = TargetOwnedOutfits.Find(Key);
			if (!Cached || Cached->Num() != Owned.Num() || !Owned.Includes(*Cached))
			{
				TargetOwnedOutfits.Add(Key, MoveTemp(Owned));
				OnTargetOutfitOwnershipChanged.Broadcast(Owner);
			}
		});
}

void UMyBondageLifeAccountSubsystem::HandleWardrobeOwnershipRejected(bool bOutfit, const FString& Owner,
	int32 Status, const TSharedPtr<FJsonObject>& Json)
{
	const TSharedPtr<FJsonObject>* Error = nullptr;
	FString Code;
	if (Status != 403 || !Json || !Json->TryGetObjectField(TEXT("error"), Error) || !Error || !*Error ||
		!(*Error)->TryGetStringField(TEXT("code"), Code) || Code != TEXT("ITEM_NOT_OWNED"))
	{
		return;
	}

	const bool bOther = bOutfit && !Owner.IsEmpty() && !Owner.Equals(AccountName, ESearchCase::IgnoreCase);
	if (bOther)
	{
		const FString Key = Owner.ToLower();
		TargetOwnedOutfits.Remove(Key);
		PendingTargetOwnership.Remove(Key);
		OnTargetOutfitOwnershipChanged.Broadcast(Owner);
		RefreshOutfitOwnershipForAccount(Owner);
	}
	else
	{
		RefreshShopOwnership();
	}
	OnSystemChatMessage.Broadcast(bOther ? TEXT("对方尚未拥有这件衣物，穿戴失败。")
		: bOutfit ? TEXT("你尚未拥有这件衣物，穿戴失败。") : TEXT("你尚未拥有这件拘束，穿戴失败。"));
}

// ---------------------------------------------------------------------------
// 商店（第二期：金币与购买）
// ---------------------------------------------------------------------------
void UMyBondageLifeAccountSubsystem::RedeemWalletCode(const FString& Code,
	TFunction<void(bool, int32, int64, const FString&, const FString&)> OnDone)
{
	auto Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("code"), Code);
	SendFriendApiRequest(TEXT("POST"), TEXT("/wallet/redeem-code"), Body,
		[WeakThis = TWeakObjectPtr<UMyBondageLifeAccountSubsystem>(this), OnDone = MoveTemp(OnDone)]
		(bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			auto* Account = WeakThis.Get();
			if (!Account) { return; }

			bool bRedeemed = false;
			int64 Amount = 0;
			FString Currency;
			if (bOk && Json && Json->TryGetBoolField(TEXT("ok"), bRedeemed) && bRedeemed &&
				Json->TryGetNumberField(TEXT("amount"), Amount) && Amount > 0 &&
				Json->TryGetStringField(TEXT("currency"), Currency) &&
				(Currency == TEXT("supporter_coin") || Currency == TEXT("money")))
			{
				Account->ApplyShopBalances(Json);
				Account->OnShopChanged.Broadcast();
				Account->RefreshShopState();
				OnDone(true, Status, Amount, Currency, FString());
				return;
			}

			FString ErrorCode;
			const TSharedPtr<FJsonObject>* Error = nullptr;
			if (Json && Json->TryGetObjectField(TEXT("error"), Error) && Error && *Error)
			{
				(*Error)->TryGetStringField(TEXT("code"), ErrorCode);
			}
			if (Status == 0 || ErrorCode == TEXT("CODE_ALREADY_USED"))
			{
				Account->RefreshShopState();
			}
			OnDone(false, Status, 0, FString(), ErrorCode);
		});
}

void UMyBondageLifeAccountSubsystem::ApplyShopBalances(const TSharedPtr<FJsonObject>& Json)
{
	if (Json)
	{
		Json->TryGetNumberField(TEXT("money"), Money);
		Json->TryGetNumberField(TEXT("supporterCoinBalance"), SupporterCoinBalance);
	}
}

void UMyBondageLifeAccountSubsystem::RefreshShopCatalog()
{
	if (bShopCatalogLoading) { return; }
	bShopCatalogLoading = true;
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("GET"), TEXT("/shop/items"), nullptr,
		[WeakThis](bool bOk, int32, const TSharedPtr<FJsonObject>& Json)
		{
			auto* Self = WeakThis.Get();
			if (!Self) { return; }
			Self->bShopCatalogLoading = false;
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			if (!bOk || !Json || !Json->TryGetArrayField(TEXT("items"), Items) || !Items) { return; }
			Self->ShopOffers.Reset();
			Self->bSupportsTicketPriceConfirmation = false;
			Json->TryGetBoolField(TEXT("supportsTicketPriceConfirmation"), Self->bSupportsTicketPriceConfirmation);
			for (const auto& Entry : *Items)
			{
				const TSharedPtr<FJsonObject>* Item = nullptr;
				if (!Entry || !Entry->TryGetObject(Item) || !Item) { continue; }
				FString Type, Id, Currency;
				int64 Price = 0;
				if ((*Item)->TryGetStringField(TEXT("itemType"), Type) &&
					(*Item)->TryGetStringField(TEXT("itemId"), Id) &&
					(*Item)->TryGetNumberField(TEXT("price"), Price) && Price > 0)
				{
					if (!(*Item)->TryGetStringField(TEXT("currency"), Currency)) { Currency = TEXT("money"); }
					if (Currency == TEXT("money") || Currency == TEXT("supporter_coin"))
					{
						Self->ShopOffers.Add(Type + TEXT("/") + Id, {Price, Currency});
					}
				}
			}
			Self->OnShopChanged.Broadcast();
		});
}

void UMyBondageLifeAccountSubsystem::RefreshShopState()
{
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("GET"), TEXT("/shop/state"), nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}

			Self->ApplyShopBalances(Json);

			Self->OwnedRestraintIds.Reset();
			Self->OwnedOutfitIds.Reset();

			auto ReadList = [Json](const TCHAR* Field, TSet<FString>& Out)
			{
				const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
				if (Json->TryGetArrayField(Field, Values) && Values)
				{
					for (const TSharedPtr<FJsonValue>& Value : *Values)
					{
						FString Id;
						if (Value.IsValid() && Value->TryGetString(Id) && !Id.IsEmpty())
						{
							Out.Add(Id);
						}
					}
				}
			};
			ReadList(TEXT("restraints"), Self->OwnedRestraintIds);
			ReadList(TEXT("outfits"), Self->OwnedOutfitIds);

			UE_LOG(LogMyBondageLife, Log, TEXT("Shop: money=%lld owned restraints=%d outfits=%d"),
				Self->Money, Self->OwnedRestraintIds.Num(), Self->OwnedOutfitIds.Num());
			Self->OnShopChanged.Broadcast();
		});
}

void UMyBondageLifeAccountSubsystem::PurchaseShopItem(const FString& ItemType, const FString& ItemId, const FString& RequestId,
	const FString& Currency, int64 ExpectedPrice)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("itemType"), ItemType);
	Body->SetStringField(TEXT("itemId"), ItemId);
	Body->SetStringField(TEXT("requestId"), RequestId);
	Body->SetStringField(TEXT("currency"), Currency);
	if (ExpectedPrice > 0)
	{
		Body->SetNumberField(TEXT("expectedPrice"), ExpectedPrice);
	}

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), TEXT("/shop/purchase"), Body,
		[WeakThis, ItemId, ItemType](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (!bOk || !Json)
			{
				FString Code;
				if (Json.IsValid())
				{
					const TSharedPtr<FJsonObject>* ErrorObject = nullptr;
					if (Json->TryGetObjectField(TEXT("error"), ErrorObject) && ErrorObject)
					{
						(*ErrorObject)->TryGetStringField(TEXT("code"), Code);
					}
					Self->ApplyShopBalances(Json);
				}
				UE_LOG(LogMyBondageLife, Warning, TEXT("Shop: purchase failed (%d) %s"), StatusCode, *Code);
				Self->OnShopPurchaseFinished.Broadcast(false, ItemId, Code);
				return;
			}

			Self->ApplyShopBalances(Json);

			bool bAlready = false;
			Json->TryGetBoolField(TEXT("alreadyOwned"), bAlready);
			UE_LOG(LogMyBondageLife, Log, TEXT("Shop: purchased %s already=%d money=%lld"), *ItemId, bAlready ? 1 : 0, Self->Money);

			// 立即把刚买的东西记入本地所有权，商店面板刷新时不必等 /shop/state 返回。
			if (ItemType == TEXT("outfit")) { Self->OwnedOutfitIds.Add(ItemId); }
			else if (ItemType == TEXT("restraint")) { Self->OwnedRestraintIds.Add(ItemId); }

			Self->RefreshShopState();
			Self->OnShopPurchaseFinished.Broadcast(true, ItemId, FString());
		});
}

void UMyBondageLifeAccountSubsystem::RequestOnlineCount(TFunction<void(int32)> OnResult)
{
	// 登录界面还没有 Token，不能用带鉴权的 SendFriendApiRequest，这里直接发公共请求。
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetHeader(TEXT("ngrok-skip-browser-warning"), TEXT("1"));
	const FString OnlineUrl = GetServerUrl().TrimEnd() + TEXT("/stats/online");
	Request->SetURL(OnlineUrl);
	UE_LOG(LogMyBondageLife, Log, TEXT("Online: GET %s"), *OnlineUrl);
	Request->SetVerb(TEXT("GET"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json; charset=utf-8"));

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	Request->OnProcessRequestComplete().BindLambda(
		[WeakThis, OnResult = MoveTemp(OnResult)](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			int32 Count = 0;
			if (bConnected && Response.IsValid() && Response->GetResponseCode() >= 200 && Response->GetResponseCode() < 300)
			{
				TSharedPtr<FJsonObject> Json;
				const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
				if (FJsonSerializer::Deserialize(Reader, Json) && Json.IsValid())
				{
					double Value = 0.0;
					if (Json->TryGetNumberField(TEXT("online"), Value))
					{
						Count = static_cast<int32>(Value);
					}
				}
			}
			if (OnResult)
			{
				OnResult(Count);
			}
		});
	Request->ProcessRequest();
}

// ---------------------------------------------------------------------------
// 任务
// ---------------------------------------------------------------------------
static bool ParseQuestEntry(const TSharedPtr<FJsonObject>& Obj, FMyBondageLifeQuestEntry& Out)
{
	if (!Obj.IsValid()) { return false; }
	double Number = 0.0;
	if (Obj->TryGetNumberField(TEXT("slot"), Number)) { Out.Slot = static_cast<int32>(Number); }
	Obj->TryGetStringField(TEXT("questId"), Out.QuestId);
	Obj->TryGetStringField(TEXT("questString"), Out.QuestString);
	Obj->TryGetStringField(TEXT("name"), Out.Name);
	Obj->TryGetStringField(TEXT("description"), Out.Description);
	if (Obj->TryGetNumberField(TEXT("progress"), Number)) { Out.Progress = static_cast<int32>(Number); }
	if (Obj->TryGetNumberField(TEXT("times"), Number)) { Out.Times = static_cast<int32>(Number); }
	Obj->TryGetBoolField(TEXT("completed"), Out.bCompleted);
	if (Obj->TryGetNumberField(TEXT("rewardMoney"), Number)) { Out.RewardMoney = static_cast<int32>(Number); }
	return Out.IsValid();
}

void UMyBondageLifeAccountSubsystem::RefreshQuests()
{
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("GET"), TEXT("/quests"), nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid()) { return; }

			Json->TryGetBoolField(TEXT("hasMaster"), Self->bHasQuestMaster);
			Self->QuestMasterAccount.Reset();
			Json->TryGetStringField(TEXT("masterAccount"), Self->QuestMasterAccount);

			double Remain = 0.0;
			if (Json->TryGetNumberField(TEXT("remainSeconds"), Remain))
			{
				Self->QuestRemainSeconds = static_cast<int32>(Remain);
			}

			Self->DailyQuests.SetNum(5);
			for (FMyBondageLifeQuestEntry& Entry : Self->DailyQuests) { Entry = FMyBondageLifeQuestEntry(); }

			const TArray<TSharedPtr<FJsonValue>>* Daily = nullptr;
			if (Json->TryGetArrayField(TEXT("daily"), Daily) && Daily)
			{
				for (int32 i = 0; i < Daily->Num() && i < 5; ++i)
				{
					const TSharedPtr<FJsonObject>* Obj = nullptr;
					if ((*Daily)[i].IsValid() && (*Daily)[i]->TryGetObject(Obj) && Obj)
					{
						ParseQuestEntry(*Obj, Self->DailyQuests[i]);
					}
				}
			}

			Self->WeeklyQuest = FMyBondageLifeQuestEntry();
			const TSharedPtr<FJsonObject>* Weekly = nullptr;
			if (Json->TryGetObjectField(TEXT("weekly"), Weekly) && Weekly)
			{
				ParseQuestEntry(*Weekly, Self->WeeklyQuest);
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Quest: refresh hasMaster=%d daily=%d weekly=%d"),
				Self->bHasQuestMaster ? 1 : 0, Self->DailyQuests.Num(), Self->WeeklyQuest.IsValid() ? 1 : 0);
			Self->OnQuestsChanged.Broadcast();
		});
}

void UMyBondageLifeAccountSubsystem::ReportQuestProgress(const FString& QuestString)
{
	if (QuestString.IsEmpty()) { return; }

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("questString"), QuestString);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), TEXT("/quests/progress"), Body,
		[WeakThis, QuestString](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self) { return; }
			UE_LOG(LogMyBondageLife, Log, TEXT("Quest: progress %s ok=%d"), *QuestString, bOk ? 1 : 0);
			Self->RefreshQuests();
		});
}

void UMyBondageLifeAccountSubsystem::RequestSlaveQuests(const FString& SlaveAccount)
{
	if (SlaveAccount.IsEmpty()) { return; }

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("GET"), FString::Printf(TEXT("/quests/%s"), *SlaveAccount), nullptr,
		[WeakThis, SlaveAccount](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid()) { return; }

			Self->SlaveQuestsAccount = SlaveAccount;
			Self->SlaveDailyQuests.SetNum(5);
			for (FMyBondageLifeQuestEntry& Entry : Self->SlaveDailyQuests) { Entry = FMyBondageLifeQuestEntry(); }

			const TArray<TSharedPtr<FJsonValue>>* Daily = nullptr;
			if (Json->TryGetArrayField(TEXT("daily"), Daily) && Daily)
			{
				for (int32 i = 0; i < Daily->Num() && i < 5; ++i)
				{
					const TSharedPtr<FJsonObject>* Obj = nullptr;
					if ((*Daily)[i].IsValid() && (*Daily)[i]->TryGetObject(Obj) && Obj)
					{
						ParseQuestEntry(*Obj, Self->SlaveDailyQuests[i]);
					}
				}
			}

			Self->SlaveWeeklyQuest = FMyBondageLifeQuestEntry();
			const TSharedPtr<FJsonObject>* Weekly = nullptr;
			if (Json->TryGetObjectField(TEXT("weekly"), Weekly) && Weekly)
			{
				ParseQuestEntry(*Weekly, Self->SlaveWeeklyQuest);
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Quest: slave quests for %s loaded"), *SlaveAccount);
			Self->OnSlaveQuestsChanged.Broadcast();
		});
}

void UMyBondageLifeAccountSubsystem::AssignSlaveQuest(const FString& SlaveAccount, const FString& SlotType, int32 SlotIndex, const FString& QuestId)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("slaveAccount"), SlaveAccount);
	Body->SetStringField(TEXT("slotType"), SlotType);
	Body->SetNumberField(TEXT("slotIndex"), SlotIndex);
	Body->SetStringField(TEXT("questId"), QuestId);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), TEXT("/quests/assign"), Body,
		[WeakThis, SlaveAccount](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self) { return; }
			UE_LOG(LogMyBondageLife, Log, TEXT("Quest: assign ok=%d status=%d"), bOk ? 1 : 0, StatusCode);
			Self->RequestSlaveQuests(SlaveAccount);
		});
}

void UMyBondageLifeAccountSubsystem::RemoveSlaveQuest(const FString& SlaveAccount, const FString& SlotType, int32 SlotIndex)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("slaveAccount"), SlaveAccount);
	Body->SetStringField(TEXT("slotType"), SlotType);
	Body->SetNumberField(TEXT("slotIndex"), SlotIndex);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("POST"), TEXT("/quests/remove"), Body,
		[WeakThis, SlaveAccount](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self) { return; }
			UE_LOG(LogMyBondageLife, Log, TEXT("Quest: remove ok=%d status=%d"), bOk ? 1 : 0, StatusCode);
			Self->RequestSlaveQuests(SlaveAccount);
		});
}

void UMyBondageLifeAccountSubsystem::RequestUpdateMakeup(int32 NewMakeupIndex)
{
	const int32 ClampedIndex = FMath::Clamp(NewMakeupIndex, 1, 64);

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("makeupIndex"), ClampedIndex);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	QueueBodyRequest(TEXT("PATCH"), TEXT("/users/me/makeup"), Body,
		[WeakThis, ClampedIndex](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Makeup: update rejected (%d)."), StatusCode);
				return;
			}

			Self->MakeupIndex = ClampedIndex;
			Self->OnMakeupChanged.Broadcast(Self->MakeupIndex);
			UE_LOG(LogMyBondageLife, Log, TEXT("Makeup: stored index %d."), Self->MakeupIndex);
		});
}

void UMyBondageLifeAccountSubsystem::RequestUpdateEye(int32 NewEyeIndex)
{
	const int32 ClampedIndex = FMath::Clamp(NewEyeIndex, 1, 64);

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("eyeIndex"), ClampedIndex);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	QueueBodyRequest(TEXT("PATCH"), TEXT("/users/me/eye"), Body,
		[WeakThis, ClampedIndex](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self) { return; }
			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Eye: update rejected (%d)."), StatusCode);
				return;
			}
			Self->EyeIndex = ClampedIndex;
			Self->OnEyeChanged.Broadcast(Self->EyeIndex);
		});
}

void UMyBondageLifeAccountSubsystem::RequestUpdateBodyProportions(int32 NewBreast, int32 NewWaist, int32 NewThigh, int32 NewShoulder)
{
	const int32 Breast = FMath::Clamp(NewBreast, 0, 3);
	const int32 Waist = FMath::Clamp(NewWaist, 0, 2);
	const int32 Thigh = FMath::Clamp(NewThigh, 0, 2);
	const int32 Shoulder = NewShoulder >= 0 ? FMath::Clamp(NewShoulder, 0, 1) : -1;

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("breastIndex"), Breast);
	Body->SetNumberField(TEXT("waistIndex"), Waist);
	Body->SetNumberField(TEXT("thighIndex"), Thigh);
	if (Shoulder >= 0)
	{
		Body->SetNumberField(TEXT("shoulderIndex"), Shoulder);
	}

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	QueueBodyRequest(TEXT("PATCH"), TEXT("/users/me/body-proportions"), Body,
		[WeakThis, Breast, Waist, Thigh, Shoulder](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self) { return; }
			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("BodyProportions: update rejected (%d)."), StatusCode);
				return;
			}
			Self->BreastIndex = Breast;
			Self->WaistIndex = Waist;
			Self->ThighIndex = Thigh;
			if (Shoulder >= 0) { Self->ShoulderIndex = Shoulder; }
		});
}

void UMyBondageLifeAccountSubsystem::RequestUpdateButtIndex(int32 NewIndex)
{
	const int32 Value = FMath::Clamp(NewIndex, 0, 2);
	auto Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("buttIndex"), Value);
	const TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	QueueBodyRequest(TEXT("PATCH"), TEXT("/users/me/body-proportions"), Body,
		[WeakThis, Value](bool bOk, int32 Status, const TSharedPtr<FJsonObject>&)
		{
			if (auto* Self = WeakThis.Get())
			{
				if (bOk)
				{
					Self->ButtIndex = Value;
				}
				else
				{
					UE_LOG(LogMyBondageLife, Warning, TEXT("BodyProportions: buttIndex update rejected (%d)."), Status);
				}
			}
		});
}

void UMyBondageLifeAccountSubsystem::RequestUpdateSkinColor(int32 NewSkinColorIndex)
{
	const int32 Clamped = FMath::Clamp(NewSkinColorIndex, 1, 64);
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("skinColorIndex"), Clamped);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	QueueBodyRequest(TEXT("PATCH"), TEXT("/users/me/skin-color"), Body,
		[WeakThis, Clamped](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self) { return; }
			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("SkinColor: update rejected (%d)."), StatusCode);
				return;
			}
			Self->SkinColorIndex = Clamped;
			UE_LOG(LogMyBondageLife, Log, TEXT("SkinColor: stored index %d."), Clamped);
		});
}

void UMyBondageLifeAccountSubsystem::RequestUpdateRoomBgm(int32 NewBgmId)
{
	const int32 Clamped = FMath::Clamp(NewBgmId, 1, 9999);
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("bgmId"), Clamped);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("PATCH"), TEXT("/users/me/room-bgm"), Body,
		[WeakThis, Clamped](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self) { return; }
			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("BGM: preference save failed (%d)."), StatusCode);
				return;
			}
			Self->LastBgmId = Clamped;
		});
}

void UMyBondageLifeAccountSubsystem::SetAllowAllBondage(bool bEnabled, TFunction<void(bool)> OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetBoolField(TEXT("allowAllBondage"), bEnabled);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("PATCH"), TEXT("/users/me"), Body,
		[WeakThis, bEnabled, OnDone](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				if (OnDone) { OnDone(false); }
				return;
			}
			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("AllowAllBondage: save failed (%d)."), StatusCode);
				if (OnDone) { OnDone(false); }
				return;
			}
			Self->bAllowAllBondage = bEnabled;
			UE_LOG(LogMyBondageLife, Log, TEXT("AllowAllBondage: %s."), bEnabled ? TEXT("on") : TEXT("off"));
			if (OnDone) { OnDone(true); }
		});
}

// ---------------------------------------------------------------------------
// 门（Door）
// ---------------------------------------------------------------------------
const FMyBondageLifeDoorState* UMyBondageLifeAccountSubsystem::FindDoor(const FString& InDoorName) const
{
	return DoorStates.FindByPredicate([&InDoorName](const FMyBondageLifeDoorState& Item)
	{
		return Item.DoorName.Equals(InDoorName, ESearchCase::IgnoreCase);
	});
}

void UMyBondageLifeAccountSubsystem::RefreshDoorStates(const FString& HostAccount)
{
	if (HostAccount.IsEmpty())
	{
		return;
	}
	DoorHostAccount = HostAccount;
	const FString Path = FString::Printf(TEXT("/door/state?hostAccount=%s"), *HostAccount);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("GET"), Path, nullptr,
		[WeakThis](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid())
			{
				return;
			}
			Self->DoorStates.Reset();
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			if (!Json->TryGetArrayField(TEXT("doors"), Items) || !Items)
			{
				Json->TryGetArrayField(TEXT("items"), Items);
			}
			if (Items)
			{
				for (const TSharedPtr<FJsonValue>& Value : *Items)
				{
					const TSharedPtr<FJsonObject> Object = Value.IsValid() ? Value->AsObject() : nullptr;
					if (!Object.IsValid()) { continue; }
					FMyBondageLifeDoorState State;
					Object->TryGetStringField(TEXT("doorName"), State.DoorName);
					Object->TryGetBoolField(TEXT("open"), State.bOpen);
					Object->TryGetBoolField(TEXT("locked"), State.bLocked);
					if (!State.DoorName.IsEmpty()) { Self->DoorStates.Add(State); }
				}
			}
			Self->OnDoorsChanged.Broadcast();
		});
}

void UMyBondageLifeAccountSubsystem::RequestDoorOpen(const FString& HostAccount, const FString& DoorName, bool bOpen)
{
	if (DoorName.IsEmpty()) { return; }
	const FString Action = bOpen ? TEXT("open") : TEXT("close");
	const FString Path = FString::Printf(TEXT("/door/%s/%s"), *DoorName, *Action);
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("hostAccount"), HostAccount);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString HostCopy = HostAccount;
	SendFriendApiRequest(TEXT("POST"), Path, Body,
		[WeakThis, HostCopy](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (Self && bOk) { Self->RefreshDoorStates(HostCopy); }
		});
}

void UMyBondageLifeAccountSubsystem::RequestDoorLock(const FString& HostAccount, const FString& DoorName, bool bLocked)
{
	if (DoorName.IsEmpty()) { return; }
	const FString Action = bLocked ? TEXT("lock") : TEXT("unlock");
	const FString Path = FString::Printf(TEXT("/door/%s/%s"), *DoorName, *Action);
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("hostAccount"), HostAccount);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString HostCopy = HostAccount;
	SendFriendApiRequest(TEXT("POST"), Path, Body,
		[WeakThis, HostCopy](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (Self && bOk) { Self->RefreshDoorStates(HostCopy); }
		});
}

void UMyBondageLifeAccountSubsystem::RequestUpdatePoses(int32 NewIdlePose, int32 NewWalkPose)
{
	const int32 Idle = FMath::Clamp(NewIdlePose, 0, 2);
	const int32 Walk = FMath::Clamp(NewWalkPose, 0, 1);

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("idlePose"), Idle);
	Body->SetNumberField(TEXT("walkPose"), Walk);

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	QueueBodyRequest(TEXT("PATCH"), TEXT("/users/me"), Body,
		[WeakThis, Idle, Walk](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self) { return; }
			if (!bOk)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Pose: update rejected (%d)."), StatusCode);
				return;
			}
			Self->IdlePose = Idle;
			Self->WalkPose = Walk;
		});
}

// ---------------------------------------------------------------------------
// 奴隶控制面板：高潮控制 / 强制下跪
// ---------------------------------------------------------------------------
const TCHAR* UMyBondageLifeAccountSubsystem::GetOrgasmControlLabel(int32 Level)
{
	static const TCHAR* Labels[] = { TEXT("禁止"), TEXT("允许"), TEXT("轻微"), TEXT("猛烈"), TEXT("寸止") };
	return Labels[FMath::Clamp(Level, 0, static_cast<int32>(UE_ARRAY_COUNT(Labels)) - 1)];
}

void UMyBondageLifeAccountSubsystem::RequestSetOrgasmControl(const FString& TargetAccount, int32 Level)
{
	const int32 Clamped = FMath::Clamp(Level, 0, 4);
	if (TargetAccount.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("level"), Clamped);

	const FString Path = FString::Printf(TEXT("/users/%s/orgasm-control"), *TargetAccount);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const TWeakObjectPtr<AMyBondageLifePlayerController> RoomController(
		Cast<AMyBondageLifePlayerController>(GetGameInstance()->GetFirstLocalPlayerController()));
	SendFriendApiRequest(TEXT("PATCH"), Path, Body,
		[WeakThis, RoomController, TargetAccount, Clamped](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk)
			{
				return;
			}
			Self->ApplyOrgasmEvent(TargetAccount, Clamped);
			if (AMyBondageLifePlayerController* PC = RoomController.Get())
			{
				PC->ServerAnnounceControlChange(TargetAccount, EMyBondageLifeControlNotice::Orgasm, Clamped);
			}
		});
}

void UMyBondageLifeAccountSubsystem::RequestSetKneel(const FString& TargetAccount, bool bForce)
{
	if (TargetAccount.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetBoolField(TEXT("force"), bForce);

	const FString Path = FString::Printf(TEXT("/users/%s/kneel"), *TargetAccount);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const TWeakObjectPtr<AMyBondageLifePlayerController> RoomController(
		Cast<AMyBondageLifePlayerController>(GetGameInstance()->GetFirstLocalPlayerController()));
	SendFriendApiRequest(TEXT("POST"), Path, Body,
		[WeakThis, RoomController, TargetAccount, bForce](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk)
			{
				return;
			}
			Self->ApplyKneelEvent(TargetAccount, bForce, bForce ? Self->GetAccountName() : FString());
			if (AMyBondageLifePlayerController* PC = RoomController.Get())
			{
				PC->ServerAnnounceControlChange(TargetAccount,
					bForce ? EMyBondageLifeControlNotice::Kneel : EMyBondageLifeControlNotice::Release, 0);
			}
		});
}

void UMyBondageLifeAccountSubsystem::ApplyOrgasmEvent(const FString& TargetAccount, int32 Level)
{
	const int32 Clamped = FMath::Clamp(Level, 0, 4);
	if (TargetAccount.Equals(GetAccountName(), ESearchCase::IgnoreCase))
	{
		OrgasmControl = Clamped;
	}
	{
		FMyBondageLifeUserProfile& Profile = UserProfiles.FindOrAdd(TargetAccount);
		Profile.Account = TargetAccount;
		Profile.OrgasmControl = Clamped;
	}
	UserProfileFetchSeconds.Remove(TargetAccount);
	OnControlStateChanged.Broadcast();
}

void UMyBondageLifeAccountSubsystem::ApplyKneelEvent(const FString& TargetAccount, bool bForced, const FString& ByAccount)
{
	if (TargetAccount.Equals(GetAccountName(), ESearchCase::IgnoreCase))
	{
		bKneelForced = bForced;
		KneelForcedBy = bForced ? ByAccount : FString();
	}
	{
		FMyBondageLifeUserProfile& Profile = UserProfiles.FindOrAdd(TargetAccount);
		Profile.Account = TargetAccount;
		Profile.bKneelForced = bForced;
		Profile.KneelForcedBy = bForced ? ByAccount : FString();
	}
	UserProfileFetchSeconds.Remove(TargetAccount);
	OnControlStateChanged.Broadcast();
}


int32 UMyBondageLifeAccountSubsystem::GetSafewordCooldownRemaining() const
{
	if (SafewordCooldownEndSeconds <= 0.0)
	{
		return 0;
	}
	return FMath::Max(0, FMath::CeilToInt(SafewordCooldownEndSeconds - FPlatformTime::Seconds()));
}
