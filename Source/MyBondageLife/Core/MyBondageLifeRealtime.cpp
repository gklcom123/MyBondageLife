// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeAccountSubsystem.h"

#include "IWebSocket.h"
#include "Json.h"
#include "MyBondageLife.h"
#include "Network/MyBondageLifeRoomSubsystem.h"
#include "Network/MyBondageLifeSessionSubsystem.h"
#include "TimerManager.h"
#include "WebSocketsModule.h"

/**
 *  Realtime channel (see docs/RealtimeAPI.md).
 *
 *  The server pushes "restraints.changed" when anybody (including a friend) touches
 *  our wardrobe, so the character refreshes without polling. Polling stays as a
 *  fallback while the socket is down.
 */
void UMyBondageLifeAccountSubsystem::ConnectRealtime()
{
	if (bRealtimeConnected || Token.IsEmpty())
	{
		return;
	}

	FString Url = GetServerUrl();
	Url.ReplaceInline(TEXT("https://"), TEXT("wss://"));
	Url.ReplaceInline(TEXT("http://"), TEXT("ws://"));
	while (Url.EndsWith(TEXT("/")))
	{
		Url.LeftChopInline(1);
	}
	Url += TEXT("/realtime?token=") + Token;

	RealtimeSocket = FWebSocketsModule::Get().CreateWebSocket(Url, TEXT(""));

	// The socket outlives the subsystem during shutdown: never call through a raw this.
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	RealtimeSocket->OnConnected().AddLambda([WeakThis]()
	{
		UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		Self->bRealtimeConnected = true;
		Self->RealtimeRetryIndex = 0;
		UE_LOG(LogMyBondageLife, Log, TEXT("Realtime: connected."));
	});

	RealtimeSocket->OnConnectionError().AddLambda([WeakThis](const FString& Error)
	{
		UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		Self->bRealtimeConnected = false;
		UE_LOG(LogMyBondageLife, Warning, TEXT("Realtime: error %s"), *Error);
		Self->ScheduleRealtimeReconnect();
	});

	RealtimeSocket->OnClosed().AddLambda([WeakThis](int32 Code, const FString& Reason, bool)
	{
		UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		Self->bRealtimeConnected = false;
		UE_LOG(LogMyBondageLife, Log, TEXT("Realtime: closed %d (%s)."), Code, *Reason);
		Self->ScheduleRealtimeReconnect();
	});

	RealtimeSocket->OnMessage().AddLambda([WeakThis](const FString& Message)
	{
		if (UMyBondageLifeAccountSubsystem* Self = WeakThis.Get())
		{
			Self->HandleRealtimeMessage(Message);
		}
	});

	RealtimeSocket->Connect();
}

void UMyBondageLifeAccountSubsystem::DisconnectRealtime()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RealtimeReconnectTimer);
	}

	if (RealtimeSocket.IsValid())
	{
		RealtimeSocket->OnConnected().Clear();
		RealtimeSocket->OnConnectionError().Clear();
		RealtimeSocket->OnClosed().Clear();
		RealtimeSocket->OnMessage().Clear();
		RealtimeSocket->Close();
		RealtimeSocket.Reset();
	}

	bRealtimeConnected = false;
	RealtimeRetryIndex = 0;
}

void UMyBondageLifeAccountSubsystem::HandleRealtimeMessage(const FString& InMessage)
{
	TSharedPtr<FJsonObject> Json;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(InMessage);
	if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid())
	{
		return;
	}

	FString Type;
	Json->TryGetStringField(TEXT("type"), Type);

	if (Type == TEXT("ping"))
	{
		if (RealtimeSocket.IsValid())
		{
			RealtimeSocket->Send(TEXT("{\"type\":\"pong\"}"));
		}
		return;
	}

	if (Type == TEXT("ready"))
	{
		// The event carries no payload on purpose: always re-read the truth.
		RefreshRestraints();
		RefreshHandItem(FString());
		return;
	}

	if (Type == TEXT("restraints.changed"))
	{
		// The event carries no payload on purpose: always re-read the truth.
		RefreshRestraints();
		return;
	}

	if (Type == TEXT("difficulty.changed"))
	{
		FString Account;
		FString DifficultyText;
		Json->TryGetStringField(TEXT("account"), Account);
		Json->TryGetStringField(TEXT("difficulty"), DifficultyText);
		if (Account.Equals(AccountName, ESearchCase::IgnoreCase) && !DifficultyText.IsEmpty())
		{
			Difficulty = DifficultyText;
			OnDifficultyChanged.Broadcast(Difficulty);
		}
		return;
	}

	if (Type == TEXT("chat.system"))
	{
		FString Text;
		FString Scope;
		Json->TryGetStringField(TEXT("text"), Text);
		Json->TryGetStringField(TEXT("scope"), Scope);
		if (!Text.IsEmpty())
		{
			if (Scope == TEXT("personal") && !OnSystemChatMessage.IsBound())
			{
				PendingPersonalSystemMessages.Add(MoveTemp(Text));
			}
			else
			{
				UE_LOG(LogMyBondageLife, Log, TEXT("Realtime: chat.system '%s'."), *Text);
				OnSystemChatMessage.Broadcast(Text);
			}
		}
		return;
	}

	if (Type == TEXT("outfits.changed"))
	{
		RefreshOutfits(FString());
		return;
	}

	if (Type == TEXT("hand_item.changed"))
	{
		FString ChangedAccount;
		Json->TryGetStringField(TEXT("account"), ChangedAccount);
		if (ChangedAccount.IsEmpty() || ChangedAccount.Equals(AccountName, ESearchCase::IgnoreCase))
		{
			RefreshHandItem(FString());
		}
		else if (ViewedAccount.Equals(ChangedAccount, ESearchCase::IgnoreCase))
		{
			RefreshHandItem(ChangedAccount);
		}
		return;
	}

	// 控制面板：高潮档位 / 强制下跪状态变化。
	if (Type == TEXT("orgasm.updated"))
	{
		FString ControlAccount;
		double ControlLevel = 1.0;
		Json->TryGetStringField(TEXT("account"), ControlAccount);
		Json->TryGetNumberField(TEXT("level"), ControlLevel);
		if (!ControlAccount.IsEmpty())
		{
			ApplyOrgasmEvent(ControlAccount, static_cast<int32>(ControlLevel));
		}
		return;
	}

	if (Type == TEXT("kneel.updated"))
	{
		FString KneelAccount;
		FString KneelBy;
		bool bForced = false;
		Json->TryGetStringField(TEXT("account"), KneelAccount);
		Json->TryGetStringField(TEXT("by"), KneelBy);
		Json->TryGetBoolField(TEXT("forced"), bForced);
		if (!KneelAccount.IsEmpty())
		{
			ApplyKneelEvent(KneelAccount, bForced, KneelBy);
		}
		return;
	}
	// 任务被发布/更新：立即刷新奴隶方主界面任务列表。
	if (Type == TEXT("quest.updated") || Type == TEXT("quests.updated"))
	{
		RefreshQuests();
		return;
	}

	// 奴隶规则变化：重新拉取一次（主人也可能是别的客户端改的）
	// 恋人/结婚
	if (Type == TEXT("traction.started") || Type == TEXT("traction.ended"))
	{
		RefreshTractionState();
		return;
	}

	if (Type == TEXT("furniture.updated"))
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const auto* Rooms = GameInstance ? GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>() : nullptr;
		const auto* Session = GameInstance ? GameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr;
		FString HostAccount;
		FString MapName;
		if (Rooms && Session && Session->IsInSession()
			&& Json->TryGetStringField(TEXT("hostAccount"), HostAccount) && !HostAccount.IsEmpty()
			&& HostAccount.Equals(Rooms->GetCurrentRoomHostAccount(), ESearchCase::IgnoreCase)
			&& (!Session->IsDedicatedConnection()
				|| (Json->TryGetStringField(TEXT("mapName"), MapName) && MapName == Session->GetDedicatedMapName())))
		{
			RefreshFurnitureState(HostAccount);
		}
		return;
	}

	// 门状态变化：重新拉取该房主的门状态（本地操作已经由复制同步，这里兜底其它端/断线重连）
	if (Type == TEXT("door.updated"))
	{
		FString InHostAccount;
		Json->TryGetStringField(TEXT("hostAccount"), InHostAccount);
		if (!InHostAccount.IsEmpty())
		{
			RefreshDoorStates(InHostAccount);
		}
		return;
	}

	if (Type == TEXT("romance_request") || Type == TEXT("marriage_request"))
	{
		RefreshNotifications();
		return;
	}

	if (Type == TEXT("romance.changed"))
	{
		RefreshRomances();
		RefreshFriendsFromServer();
		return;
	}

	if (Type == TEXT("contracts.changed"))
	{
		FString ChangedAccount;
		Json->TryGetStringField(TEXT("slaveAccount"), ChangedAccount);
		if (!ViewedRulesAccount.IsEmpty() && ViewedRulesAccount.Equals(ChangedAccount, ESearchCase::IgnoreCase))
		{
			RefreshRulesFor(ChangedAccount, {});
		}
		RefreshContractState();
		RefreshFriendsFromServer();
		RefreshRules();
		return;
	}

	if (Type == TEXT("rules.changed"))
	{
		FString ChangedAccount;
		Json->TryGetStringField(TEXT("account"), ChangedAccount);
		if (ChangedAccount.IsEmpty() || ChangedAccount.Equals(AccountName, ESearchCase::IgnoreCase))
		{
			RefreshRules();
		}
		if (!ViewedRulesAccount.IsEmpty() && (ChangedAccount.IsEmpty() || ViewedRulesAccount.Equals(ChangedAccount, ESearchCase::IgnoreCase)))
		{
			RefreshRulesFor(ViewedRulesAccount, {});
		}
		return;
	}

	if (Type == TEXT("room.closed"))
	{
		FString RoomId;
		FString Reason;
		Json->TryGetStringField(TEXT("roomId"), RoomId);
		Json->TryGetStringField(TEXT("reason"), Reason);
		UE_LOG(LogMyBondageLife, Warning, TEXT("Realtime: room.closed %s (%s)"), *RoomId, *Reason);
		OnRoomClosed.Broadcast(RoomId, Reason);
		return;
	}

	if (Type == TEXT("error"))
	{
		FString Code;
		Json->TryGetStringField(TEXT("code"), Code);
		UE_LOG(LogMyBondageLife, Warning, TEXT("Realtime: server error %s"), *Code);
	}
}

void UMyBondageLifeAccountSubsystem::Deinitialize()
{
	DisconnectRealtime();
	Super::Deinitialize();
}

void UMyBondageLifeAccountSubsystem::ScheduleRealtimeReconnect()
{
	UWorld* World = GetWorld();
	if (!World || Token.IsEmpty())
	{
		return;
	}

	static const float Delays[] = { 1.0f, 2.0f, 5.0f, 10.0f, 30.0f };
	const int32 Index = FMath::Clamp(RealtimeRetryIndex, 0, UE_ARRAY_COUNT(Delays) - 1);
	++RealtimeRetryIndex;

	World->GetTimerManager().SetTimer(RealtimeReconnectTimer, this,
		&UMyBondageLifeAccountSubsystem::ConnectRealtime, Delays[Index], false);
}
