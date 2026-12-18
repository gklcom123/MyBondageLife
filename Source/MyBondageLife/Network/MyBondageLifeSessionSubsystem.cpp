// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyBondageLifeSessionSubsystem.h"

#include "MyBondageLifePlayerController.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Network/MyBondageLifeGameInstance.h"
#include "Core/MyBondageLifeAudioSubsystem.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "UI/MyBondageLifeUIStyle.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Input/SButton.h"
#include "Styling/SlateBrush.h"
#include "TextureResource.h"
#include "Engine/Texture2D.h"
#include "Engine/NetConnection.h"
#include "Engine/PendingNetGame.h"
#include "Dom/JsonObject.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "IPAddress.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "MyBondageLife.h"
#include "MyBondageLifeLanDiscoverySubsystem.h"
#include "MyBondageLifeRoomSubsystem.h"
#include "Core/MyBondageLifeEOSSubsystem.h"
#include "Serialization/JsonSerializer.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

namespace
{
	const TCHAR* IpNetDriverClass = TEXT("/Script/OnlineSubsystemUtils.IpNetDriver");
	const TCHAR* EOSNetDriverClass = TEXT("/Script/SocketSubsystemEOS.NetDriverEOS");

	bool IsLocalDedicatedHost(const UGameInstance* GameInstance, const FMyBondageLifeServerRoom& Room)
	{
		const auto* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>();
		if (!Account || Room.HostAccount.IsEmpty() || Room.DedicatedInstanceId.IsEmpty()
			|| !Room.HostAccount.Equals(Account->GetAccountName(), ESearchCase::IgnoreCase))
		{
			return false;
		}

		const FString LocalAppData = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
		if (LocalAppData.IsEmpty()) { return false; }
		const FString RouteFile = FPaths::Combine(LocalAppData, TEXT("MyBondageLife/DedicatedDevice/local-route.json"));
		const FFileStatData Stat = IFileManager::Get().GetStatData(*RouteFile);
		const double Age = (FDateTime::UtcNow() - Stat.ModificationTime).GetTotalSeconds();
		if (!Stat.bIsValid || Stat.FileSize <= 0 || Stat.FileSize > 2048 || Age < -2.0 || Age > 25.0)
		{
			return false;
		}

		FString Text, RoomId, InstanceId, PublicEndpoint;
		int32 Generation = 0;
		int32 ProcessId = 0;
		TSharedPtr<FJsonObject> Route;
		return FFileHelper::LoadFileToString(Text, *RouteFile)
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Route) && Route
			&& Route->TryGetStringField(TEXT("roomId"), RoomId) && RoomId.Equals(Room.RoomId, ESearchCase::IgnoreCase)
			&& Route->TryGetStringField(TEXT("instanceId"), InstanceId) && InstanceId == Room.DedicatedInstanceId
			&& Route->TryGetNumberField(TEXT("generation"), Generation) && Generation == Room.DedicatedGeneration
			&& Route->TryGetStringField(TEXT("endpoint"), PublicEndpoint) && PublicEndpoint == Room.DedicatedEndpoint
			&& Route->TryGetNumberField(TEXT("pid"), ProcessId) && ProcessId > 0
			&& FPlatformProcess::IsApplicationRunning(static_cast<uint32>(ProcessId));
	}

	/**
	 *  Picks the transport used for the next travel.
	 *
	 *  The project defaults GameNetDriver to EOS. Local (LAN) rooms need plain IP:
	 *  two instances on one machine share a single EOS device id, so they cannot
	 *  address each other over EOS. Setting the definition before travelling makes
	 *  the engine create the requested driver.
	 */
	void ForceGameNetDriverClass(const TCHAR* DriverClassName)
	{
		if (!GEngine)
		{
			return;
		}

		// 编辑器（含 PIE）里不强制 EOS NetDriver：PIE 结束时 SocketSubsystemEOS
	// 模块可能已被卸载，OnlineSubsystemUtils 拆除驱动会空指针崩溃（EXCEPTION_ACCESS_VIOLATION 0x0）。
	if (GIsEditor)
	{
		UE_LOG(LogMyBondageLife, Log, TEXT("NetDriver: force skipped in editor (%s)"), DriverClassName);
		return;
	}

	for (FNetDriverDefinition& Definition : GEngine->NetDriverDefinitions)
		{
			if (Definition.DefName == FName(TEXT("GameNetDriver")))
			{
				Definition.DriverClassName = FName(DriverClassName);
				UE_LOG(LogMyBondageLife, Log, TEXT("NetDriver: GameNetDriver -> %s"), DriverClassName);
			}
		}
	}
}

FString UMyBondageLifeSessionSubsystem::FindRoomMapPackage(const FString& MapName)
{
	if (MapName.IsEmpty() || MapName.Contains(TEXT("/")))
	{
		return FString();
	}
	const FString Package = TEXT("/Game/ThirdPerson/") + MapName;
	return FPackageName::IsValidLongPackageName(Package) && FPackageName::DoesPackageExist(Package)
		? Package : FString();
}

bool UMyBondageLifeSessionSubsystem::HostRoom(const FString& InRoomName)
{
	UGameInstance* GameInstance = GetGameInstance();
	UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
	if (!World)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("HostRoom: no world available."));
		return false;
	}

	const FString LevelName = FindRoomMapPackage(RoomSettings.MapName);
	if (LevelName.IsEmpty())
	{
		return false;
	}

	RoomName = InRoomName.IsEmpty() ? FString(TEXT("LAN Room")) : InRoomName;
	RoomId = FGuid::NewGuid().ToString(EGuidFormats::Short);
	HostIp = ResolveLocalIPv4();
	GamePort = DefaultGamePort;
	MaxPlayers = RoomSettings.MaxPlayers > 0 ? RoomSettings.MaxPlayers : DefaultMaxPlayers;
	SetRoomDisplayMeta(RoomSettings.Language, RoomSettings.VisitMode);
	{
		const UMyBondageLifeAccountSubsystem* Acc = GameInstance ? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
		SetRoomOwnerInfo(Acc ? Acc->GetAccountName() : FString(), RoomSettings.Admins);
		UE_LOG(LogMyBondageLife, Log, TEXT("BGM owner info (host): host=%s admins=[%s]"), Acc ? *Acc->GetAccountName() : TEXT(""), *RoomSettings.Admins);
	}
	bInSession = true;
	bHosting = true;
	bHostingEOS = false;
	RoomDescription = RoomSettings.Description;
	++RoomInfoRevision;

	if (UMyBondageLifeRoomSubsystem* Rooms = GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>())
	{
		if (const UMyBondageLifeAccountSubsystem* Acc = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Rooms->SetCurrentRoomHostAccount(Acc->GetAccountName());
		}
	}

	AnnounceLanRoom();

	UE_LOG(LogMyBondageLife, Log, TEXT("HostRoom: hosting '%s' at %s:%d on level '%s'"),
		*RoomName, *HostIp, GamePort, *LevelName);

	// Local rooms use plain IP so several instances on one machine can connect.
	ForceGameNetDriverClass(IpNetDriverClass);
	UGameplayStatics::OpenLevel(World, FName(*LevelName), true, TEXT("listen"));
	return true;
}

void UMyBondageLifeSessionSubsystem::AnnounceLanRoom()
{
	auto* Discovery = GetGameInstance()->GetSubsystem<UMyBondageLifeLanDiscoverySubsystem>();
	if (!Discovery)
	{
		return;
	}
	FMyBondageLifeRoomInfo Room;
	Room.RoomId = RoomId;
	Room.RoomName = RoomName;
	Room.HostAddress = HostIp;
	Room.Port = GamePort;
	Room.CurrentPlayers = FMath::Max(1, GetPlayerCount());
	Room.MaxPlayers = MaxPlayers;
	Room.MaxPlayersSetting = MaxPlayers;
	Room.Description = RoomSettings.Description;
	Room.Language = RoomSettings.Language;
	Room.VisitMode = RoomSettings.VisitMode;
	Room.bHasPassword = !RoomSettings.Password.IsEmpty();
	Room.Admins = RoomSettings.Admins;
	Room.Whitelist = RoomSettings.Whitelist;
	Room.Blacklist = RoomSettings.Blacklist;
	Room.HostAccount = RoomHostAccount;
	Discovery->StartAnnouncing(Room);
}

void UMyBondageLifeSessionSubsystem::UpdateHostedRoomSettings(const FMyBondageLifeRoomSettings& Settings,
	bool bChangePassword, TFunction<void(const FText&)> OnDone)
{
	if (!IsHosting() || !IsInSession() || !GetWorld() || GetWorld()->GetNetMode() == NM_Client)
	{
		OnDone(FText::FromString(TEXT("只有房主可以修改房间信息")));
		return;
	}
	if (Settings.MaxPlayers < GetPlayerCount())
	{
		OnDone(FText::FromString(TEXT("人数上限不能低于当前房间人数")));
		return;
	}
	if (!bHostingEOS)
	{
		FMyBondageLifeRoomSettings Saved = Settings;
		Saved.MapName = RoomSettings.MapName;
		ApplyHostedRoomSettings(Saved);
		AnnounceLanRoom();
		OnDone(FText::GetEmpty());
		return;
	}

	auto* Rooms = GetGameInstance()->GetSubsystem<UMyBondageLifeRoomSubsystem>();
	if (!Rooms)
	{
		OnDone(FText::FromString(TEXT("房间服务不可用")));
		return;
	}
	FMyBondageLifeRoomSettings Requested = Settings;
	Requested.MapName = RoomSettings.MapName;
	Rooms->UpdateHostedRoom(Requested, bChangePassword,
		[WeakThis = TWeakObjectPtr<UMyBondageLifeSessionSubsystem>(this), OnDone = MoveTemp(OnDone)]
		(const FText& Error, const FMyBondageLifeRoomSettings& Saved)
		{
			if (auto* Self = WeakThis.Get(); Self && Self->IsInSession() && Self->IsHosting())
			{
				if (Error.IsEmpty())
				{
					Self->ApplyHostedRoomSettings(Saved);
				}
				OnDone(Error);
			}
		});
}

void UMyBondageLifeSessionSubsystem::ApplyHostedRoomSettings(const FMyBondageLifeRoomSettings& Settings)
{
	RoomSettings = Settings;
	SetJoinedRoomInfo(Settings.Name, Settings.MaxPlayers);
	SetRoomDisplayMeta(Settings.Language, Settings.VisitMode);
	RoomDescription = Settings.Description;
	RoomAdminsCsv = Settings.Admins;
	if (const AGameModeBase* Mode = GetWorld()->GetAuthGameMode(); Mode && Mode->GameSession)
	{
		Mode->GameSession->MaxPlayers = Settings.MaxPlayers;
	}
	++RoomInfoRevision;
}

bool UMyBondageLifeSessionSubsystem::JoinRoom(const FMyBondageLifeRoomInfo& Room)
{
	SetRoomDisplayMeta(Room.Language, Room.VisitMode);
	UE_LOG(LogMyBondageLife, Log, TEXT("BGM owner info (join): host=%s admins=[%s]"), *Room.HostAccount, *Room.Admins);
	SetRoomOwnerInfo(Room.HostAccount, Room.Admins);
	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		return false;
	}

	APlayerController* PlayerController = GameInstance->GetFirstLocalPlayerController();
	if (!PlayerController)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("JoinRoom: no local player controller."));
		return false;
	}

	if (Room.HostAddress.IsEmpty() || Room.Port <= 0)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("JoinRoom: invalid room endpoint."));
		return false;
	}

	RoomId = Room.RoomId;
	RoomName = Room.RoomName;
	MaxPlayers = Room.MaxPlayers;
	if (UMyBondageLifeRoomSubsystem* Rooms = GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>())
	{
		Rooms->SetCurrentRoomHostAccount(Room.HostAccount);
		UE_LOG(LogMyBondageLife, Log, TEXT("LAN join: hostAccount=[%s]"), *Room.HostAccount);
	}
	HostIp = Room.HostAddress;
	GamePort = Room.Port;
	ReconnectAddress = Room.GetEndpoint();

	// Watch the connection: a host that dies without a goodbye leaves us stranded.
	StartClientWatchdog();
	MaxPlayers = Room.MaxPlayers > 0 ? Room.MaxPlayers : DefaultMaxPlayers;
	bInSession = true;
	bHosting = false;

	// A joined client stops beaconing in case it was hosting before.
	if (UMyBondageLifeLanDiscoverySubsystem* Discovery = GameInstance->GetSubsystem<UMyBondageLifeLanDiscoverySubsystem>())
	{
		Discovery->StopAnnouncing();
	}

	const FString Endpoint = Room.GetEndpoint();
	UE_LOG(LogMyBondageLife, Log, TEXT("JoinRoom: travelling to '%s' (%s)"), *RoomName, *Endpoint);

	// Local rooms use plain IP so several instances on one machine can connect.
	ForceGameNetDriverClass(IpNetDriverClass);
	PlayerController->ClientTravel(Endpoint, ETravelType::TRAVEL_Absolute);
	return true;
}

bool UMyBondageLifeSessionSubsystem::HostRoomWithEOS(const FString& InRoomName, const FString& HostPuid)
{
	if (HostPuid.IsEmpty())
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("HostRoomWithEOS: empty EOS PUID."));
		return false;
	}

	UGameInstance* GameInstance = GetGameInstance();
	UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
	if (!World)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("HostRoomWithEOS: no world available."));
		return false;
	}

	// Hosting from a client world (for example right after a failed join) has no
	// game mode and ends in "Couldn't spawn player". Require returning to the
	// menu/standalone world first.
	if (World->GetNetMode() == NM_Client)
	{
		UE_LOG(LogMyBondageLife, Warning,
			TEXT("HostRoomWithEOS: refused to host while the world is still a client."));
		return false;
	}

	const FString MapPackage = FindRoomMapPackage(RoomSettings.MapName);
	if (MapPackage.IsEmpty())
	{
		return false;
	}

	RoomName = InRoomName.IsEmpty() ? FString(TEXT("Room")) : InRoomName;
	RoomId.Reset();
	HostIp = HostPuid;
	GamePort = DefaultGamePort;
	MaxPlayers = RoomSettings.MaxPlayers > 0 ? RoomSettings.MaxPlayers : DefaultMaxPlayers;
	SetRoomDisplayMeta(RoomSettings.Language, RoomSettings.VisitMode);
	{
		const UMyBondageLifeAccountSubsystem* Acc = GameInstance ? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
		SetRoomOwnerInfo(Acc ? Acc->GetAccountName() : FString(), RoomSettings.Admins);
		UE_LOG(LogMyBondageLife, Log, TEXT("BGM owner info (host): host=%s admins=[%s]"), Acc ? *Acc->GetAccountName() : TEXT(""), *RoomSettings.Admins);
	}
	bInSession = true;
	bHosting = true;
	bHostingEOS = true;
	RoomDescription = RoomSettings.Description;
	++RoomInfoRevision;

	if (UMyBondageLifeLanDiscoverySubsystem* Discovery = GameInstance->GetSubsystem<UMyBondageLifeLanDiscoverySubsystem>())
	{
		Discovery->StopAnnouncing();
	}

	PendingHostPuid = HostPuid;
	PendingMapName = RoomSettings.MapName;

	// 若还有未完成的加入/连接（PendingNetGame），直接 OpenLevel(?listen) 会让世界停留在 Client 模式，
	// 导致 "No game mode set" / "Couldn't spawn player" 致命错误；先单独重载当前地图清掉连接，再延迟托管。
	if (World->GetNetMode() == NM_Client || World->GetNetDriver())
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("HostRoomWithEOS: clearing pending client connection before hosting."));

		const FString MapToReload = FindRoomMapPackage(DefaultRoomMapName());
		UGameplayStatics::OpenLevel(World, FName(*MapToReload), true);

		TWeakObjectPtr<UMyBondageLifeSessionSubsystem> WeakThis(this);
		GameInstance->GetTimerManager().SetTimer(RehostTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis, InRoomName, HostPuid]()
		{
			if (UMyBondageLifeSessionSubsystem* Self = WeakThis.Get())
			{
				Self->HostRoomWithEOS(InRoomName, HostPuid);
			}
		}), 1.5f, false);
		return true;
	}

	// Cloud rooms go through EOS P2P.
	ForceGameNetDriverClass(EOSNetDriverClass);

	UE_LOG(LogMyBondageLife, Log, TEXT("HostRoomWithEOS: hosting '%s' as an EOS listen server (PUID %s)."),
		*RoomName, *HostPuid);

	UGameplayStatics::OpenLevel(World, FName(*MapPackage), true, TEXT("listen"));
	GameInstance->GetTimerManager().SetTimer(
		PendingRoomTimer,
		FTimerDelegate::CreateUObject(this, &UMyBondageLifeSessionSubsystem::CreatePendingRoom),
		2.0f,
		false);
	return true;
}

void UMyBondageLifeSessionSubsystem::CreatePendingRoom()
{
	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeRoomSubsystem* Rooms = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>()
		: nullptr;

	if (!Rooms)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("CreatePendingRoom: room subsystem unavailable."));
		return;
	}

	const UWorld* World = GameInstance->GetWorld();
	if (World && World->GetNetMode() == NM_ListenServer &&
		UGameplayStatics::GetCurrentLevelName(World) == PendingMapName)
	{
		Rooms->CreateRoom(RoomName, PendingHostPuid, PendingMapName, MaxPlayers, RoomSettings);
	}
	else
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("CreatePendingRoom: listen server did not open %s"), *PendingMapName);
	}
}

bool UMyBondageLifeSessionSubsystem::JoinServerRoom(const FMyBondageLifeServerRoom& Room)
{
	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		return false;
	}

	APlayerController* PlayerController = GameInstance->GetFirstLocalPlayerController();
	if (!PlayerController) { return false; }
	FString DedicatedAddress;
	if (Room.bDedicated && UMyBondageLifeRoomSubsystem::IsDedicatedPreviewEnabled())
	{
		FString Host;
		FString PortText;
		auto IsSafeOption = [](const FString& Value)
		{
			if (Value.Len() < 8 || Value.Len() > 256) { return false; }
			for (const TCHAR C : Value)
			{
				const bool bAsciiAlnum = (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9');
				if (!bAsciiAlnum && C != '-' && C != '_') { return false; }
			}
			return true;
		};
		int32 Port = 0;
		const bool bLocalPreview = UMyBondageLifeRoomSubsystem::IsDedicatedLocalPreviewEnabled();
		FIPv4Address HostAddress;
		if (Room.DedicatedEndpoint.Split(TEXT(":"), &Host, &PortText)
			&& FIPv4Address::Parse(Host, HostAddress) && (!bLocalPreview || Host == TEXT("127.0.0.1"))
			&& LexTryParseString(Port, *PortText) && Port > 0 && Port <= 65535
			&& IsSafeOption(Room.JoinTicket) && IsSafeOption(Room.JoinChallenge))
		{
			const bool bUseLoopback = !bLocalPreview && IsLocalDedicatedHost(GameInstance, Room);
			DedicatedAddress = FString::Printf(TEXT("%s:%d?MBLTicket=%s?MBLChallenge=%s"),
				bUseLoopback ? TEXT("127.0.0.1") : *HostAddress.ToString(), Port, *Room.JoinTicket, *Room.JoinChallenge);
			if (bUseLoopback)
			{
				UE_LOG(LogMyBondageLife, Log, TEXT("Dedicated room: connecting to the verified local instance."));
			}
			if (!bLocalPreview || !Room.TransportKeyId.IsEmpty() || !Room.TransportKey.IsEmpty())
			{
				auto* Transport = Cast<UMyBondageLifeGameInstance>(GameInstance);
				if (!Transport || !IsSafeOption(Room.TransportKeyId) || !Transport->PrepareDedicatedEncryption(Room.TransportKey))
				{
					return false;
				}
				DedicatedAddress += TEXT("?EncryptionToken=") + Room.TransportKeyId;
			}
		}
	}
	if (Room.bDedicated ? DedicatedAddress.IsEmpty() : Room.HostPuid.IsEmpty())
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("JoinServerRoom: no local player controller or empty host PUID."));
		return false;
	}

	RoomId = Room.RoomId;
	RoomName = Room.RoomName;
	MaxPlayers = Room.MaxPlayers;
	if (UMyBondageLifeRoomSubsystem* Rooms = GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>())
	{
		Rooms->SetCurrentRoomHostAccount(Room.HostAccount);
		UE_LOG(LogMyBondageLife, Log, TEXT("LAN join: hostAccount=[%s]"), *Room.HostAccount);
	}
	HostIp = Room.bDedicated ? Room.DedicatedEndpoint : Room.HostPuid;
	// Rejoining a dedicated room requires a fresh grant from the menu.
	ReconnectAddress = Room.bDedicated ? FString() : Room.GetEOSAddress();
	MaxPlayers = Room.MaxPlayers > 0 ? Room.MaxPlayers : DefaultMaxPlayers;
	bInSession = true;
	bHosting = false;
	bDedicatedConnection = Room.bDedicated;
	DedicatedInstanceId = Room.DedicatedInstanceId;
	DedicatedMapName = Room.bDedicated && Room.MapName.IsEmpty() ? DefaultRoomMapName() : Room.MapName;
	DedicatedGeneration = Room.DedicatedGeneration;
	++DedicatedJoinSerial;
	if (Room.bDedicated)
	{
		SetRoomOwnerInfo(Room.HostAccount, FString::Join(Room.Admins, TEXT(",")));
	}

	StartClientWatchdog();

	if (UMyBondageLifeLanDiscoverySubsystem* Discovery = GameInstance->GetSubsystem<UMyBondageLifeLanDiscoverySubsystem>())
	{
		Discovery->StopAnnouncing();
	}

	if (Room.bDedicated)
	{
		ForceGameNetDriverClass(IpNetDriverClass);
		PlayerController->ClientTravel(DedicatedAddress, ETravelType::TRAVEL_Absolute);
		return true;
	}

	ForceGameNetDriverClass(EOSNetDriverClass);

	const FString Address = Room.GetEOSAddress();
	UE_LOG(LogMyBondageLife, Log, TEXT("JoinServerRoom: travelling to '%s' (%s)."), *RoomName, *Address);

	if (const UMyBondageLifeEOSSubsystem* EOS = GameInstance->GetSubsystem<UMyBondageLifeEOSSubsystem>())
	{
		if (EOS->GetProductUserId() == Room.HostPuid)
		{
			UE_LOG(LogMyBondageLife, Warning,
				TEXT("JoinServerRoom: 本机与房主 PUID 相同。同一台机器多开实例会共用一个 EOS 设备身份，"
					"EOS 无法区分两个实例；请用两台机器测试穿透。"));
		}
	}

	PlayerController->ClientTravel(Address, ETravelType::TRAVEL_Absolute);
	return true;
}

bool UMyBondageLifeSessionSubsystem::IsDedicatedRoomOwner() const
{
	if (!bInSession || !bDedicatedConnection || RoomId.IsEmpty() || !GetGameInstance()) { return false; }
	const auto* Rooms = GetGameInstance()->GetSubsystem<UMyBondageLifeRoomSubsystem>();
	const auto* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>();
	return Rooms && Account && !Account->GetAccountName().IsEmpty()
		&& Account->GetAccountName().Equals(Rooms->GetCurrentRoomHostAccount(), ESearchCase::IgnoreCase);
}

bool UMyBondageLifeSessionSubsystem::GetDedicatedWriteContext(FString& OutInstanceId, int32& OutGeneration,
	uint64& OutJoinSerial) const
{
	if (!IsDedicatedConnection() || DedicatedInstanceId.IsEmpty() || DedicatedGeneration <= 0)
	{
		return false;
	}
	OutInstanceId = DedicatedInstanceId;
	OutGeneration = DedicatedGeneration;
	OutJoinSerial = DedicatedJoinSerial;
	return true;
}

void UMyBondageLifeSessionSubsystem::HandleStaleDedicatedWrite(uint64 RequestJoinSerial)
{
	if (!IsDedicatedConnection() || RequestJoinSerial != DedicatedJoinSerial || DedicatedInstanceId.IsEmpty())
	{
		return;
	}
	DedicatedInstanceId.Reset();
	DedicatedGeneration = 0;
	bLeavePending = true;
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 6.0f, FColor::Yellow,
			TEXT("自建服务器房间已更新，请从房间列表重新加入"));
	}
}

void UMyBondageLifeSessionSubsystem::LeaveRoom()
{
	const bool bLeavingDedicated = bDedicatedConnection;
	if (bReconnecting || ReconnectOverlay.IsValid())
	{
		EndReconnect(false);
	}

	UGameInstance* GameInstance = GetGameInstance();
	UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;

	if (GameInstance)
	{
		if (bLeavingDedicated)
		{
			if (auto* Transport = Cast<UMyBondageLifeGameInstance>(GameInstance))
			{
				Transport->ClearDedicatedEncryption();
			}
		}
		GameInstance->GetTimerManager().ClearTimer(PendingRoomTimer);

		if (UMyBondageLifeLanDiscoverySubsystem* Discovery = GameInstance->GetSubsystem<UMyBondageLifeLanDiscoverySubsystem>())
		{
			Discovery->StopAnnouncing();
		}

		if (UMyBondageLifeRoomSubsystem* Rooms = GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>())
		{
			Rooms->LeaveRoom();
		}
	}

	// On the host this ends the room for everyone: a client left in a world without a
	// server cannot play, so it is sent back to the main menu too.
	if (World && World->GetNetMode() != NM_Client)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (AMyBondageLifePlayerController* OtherController = Cast<AMyBondageLifePlayerController>(It->Get()))
			{
				if (!OtherController->IsLocalController())
				{
					OtherController->ClientHostLeftRoom();
				}
			}
		}
	}

	StopClientWatchdog();
	bReconnecting = false;
	ReconnectAddress.Reset();

	bInSession = false;
	bHosting = false;
	bDedicatedConnection = false;
	DedicatedInstanceId.Reset();
	DedicatedMapName.Reset();
	DedicatedGeneration = 0;
	RoomId.Reset();
	RoomName.Reset();

	if (!World)
	{
		return;
	}

	if (bLeavingDedicated && GEngine && World->GetNetMode() == NM_Client)
	{
		GEngine->HandleDisconnect(World, World->GetNetDriver());
		return;
	}

	const FString LevelName = FindRoomMapPackage(DefaultRoomMapName());
	UGameplayStatics::OpenLevel(World, FName(*LevelName), true);
}

FString UMyBondageLifeSessionSubsystem::GetHostEndpoint() const
{
	return FString::Printf(TEXT("%s:%d"), *HostIp, GamePort);
}

int32 UMyBondageLifeSessionSubsystem::GetPlayerCount() const
{
	// PlayerArray is replicated, so this is right on the host and on every client.
	const UGameInstance* GameInstance = GetGameInstance();
	const UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;

	return GameState ? GameState->PlayerArray.Num() : 0;
}

FString UMyBondageLifeSessionSubsystem::ResolveLocalIPv4()
{
	if (ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
	{
		bool bCanBindAll = false;
		const TSharedRef<FInternetAddr> LocalAddress = SocketSubsystem->GetLocalHostAddr(*GLog, bCanBindAll);
		const FString AddressString = LocalAddress->ToString(false);
		if (!AddressString.IsEmpty() && AddressString != TEXT("0.0.0.0"))
		{
			return AddressString;
		}
	}

	return TEXT("127.0.0.1");
}

void UMyBondageLifeSessionSubsystem::StartClientWatchdog()
{
	if (ClientWatchdogHandle.IsValid())
	{
		return;
	}

	bClientEverConnected = false;
	ClientDisconnectSeconds = 0.0f;

	ClientWatchdogHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,
		[this](float DeltaTime)
		{
			if (!bInSession || bHosting)
			{
				if (ReconnectOverlay.IsValid())
				{
					EndReconnect(false);
				}
				ClientDisconnectSeconds = 0.0f;
				return true;
			}

			if (bReconnecting)
			{
				if (APlayerController* ReconnectPC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr)
				{
					ReconnectPC->SetIgnoreMoveInput(true);
					ReconnectPC->SetIgnoreLookInput(true);
					ReconnectPC->SetInputMode(FInputModeUIOnly());
					ReconnectPC->bShowMouseCursor = true;
				}
				ReconnectElapsed = static_cast<float>(FPlatformTime::Seconds() - ReconnectStartedAtSeconds);
				const int32 Remaining = FMath::Max(0, FMath::CeilToInt(ReconnectWindowSeconds - ReconnectElapsed));
				if (Remaining != ReconnectShownSeconds)
				{
					ReconnectShownSeconds = Remaining;
					UpdateReconnectOverlay(FString::Printf(TEXT("连接中断，正在重连… %d 秒"), Remaining));
				}

				UPendingNetGame* PendingReconnect = GEngine ? GEngine->PendingNetGameFromWorld(GetWorld()) : nullptr;
				UNetConnection* PendingConnection = (PendingReconnect && PendingReconnect->NetDriver)
					? PendingReconnect->NetDriver->ServerConnection : nullptr;
				const UNetDriver* ReconnectDriver = GetWorld() ? GetWorld()->GetNetDriver() : nullptr;
				UNetConnection* ReconnectConnection = PendingConnection;
				if (!ReconnectConnection && ReconnectDriver)
				{
					ReconnectConnection = ReconnectDriver->ServerConnection;
				}

				static int32 LastLoggedSecond = -1;
				if (FMath::FloorToInt(ReconnectElapsed) != LastLoggedSecond)
				{
					LastLoggedSecond = FMath::FloorToInt(ReconnectElapsed);
					UE_LOG(LogMyBondageLife, Warning, TEXT("Session: reconnect state %.1f s pending=%d conn=%d state=%d world=%d"),
						ReconnectElapsed, PendingReconnect ? 1 : 0, ReconnectConnection ? 1 : 0,
						ReconnectConnection ? static_cast<int32>(ReconnectConnection->GetConnectionState()) : -1,
						GetWorld() ? static_cast<int32>(GetWorld()->GetNetMode()) : -1);
				}

				const bool bWorldReady = GetWorld() && GetWorld()->HasBegunPlay() && GetWorld()->GetNetMode() == NM_Client;
				const bool bReconnected = bReconnectTravelIssued && ReconnectElapsed >= 1.0f && bWorldReady
					&& ReconnectConnection != nullptr && ReconnectConnection->GetConnectionState() == USOCK_Open;
				if (bReconnected)
				{
					EndReconnect(true);
					return true;
				}

				if (ReconnectElapsed >= ReconnectWindowSeconds)
				{
					UE_LOG(LogMyBondageLife, Warning, TEXT("Session: reconnect timed out after %.0f s, leaving the room."), ReconnectWindowSeconds);
					EndReconnect(false);
					LeaveRoom();
					return true;
				}

				const double NowSeconds = FPlatformTime::Seconds();
				const bool bConnectionInProgress = PendingReconnect != nullptr || ReconnectConnection != nullptr;
				if (!bConnectionInProgress && NowSeconds - ReconnectLastAttemptSeconds >= ReconnectAttemptSeconds)
				{
					AttemptReconnect();
				}
				return true;
			}

			// A pending engine notification wins immediately.
			if (bLeavePending)
			{
				bLeavePending = false;
				LeaveRoom();
				return true;
			}

			const UWorld* World = GetWorld();
			if (!World)
			{
				return true;
			}

			// No NetMode test on purpose: once the connection drops the world can fall
			// back to standalone and we still have to leave.
			const UNetDriver* Driver = World->GetNetDriver();
			const bool bConnected = Driver != nullptr && Driver->ServerConnection != nullptr;

			if (bConnected)
			{
				bClientEverConnected = true;
				ClientDisconnectSeconds = 0.0f;
				return true;
			}

			// The host went away (killed process / crash): there is no RPC to receive,
			// so the missing connection is the only signal.
			if (bClientEverConnected)
			{
				ClientDisconnectSeconds += DeltaTime;
				if (ClientDisconnectSeconds >= 1.5f)
				{
					ClientDisconnectSeconds = 0.0f;
					if (!ReconnectAddress.IsEmpty())
					{
						BeginReconnect();
					}
					else
					{
						UE_LOG(LogMyBondageLife, Log, TEXT("Session: lost the host connection, leaving the room."));
						bClientEverConnected = false;
						LeaveRoom();
					}
				}
			}

			return true;
		}), 0.5f);
}

void UMyBondageLifeSessionSubsystem::StopClientWatchdog()
{
	if (ClientWatchdogHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ClientWatchdogHandle);
		ClientWatchdogHandle.Reset();
	}

	bClientEverConnected = false;
	ClientDisconnectSeconds = 0.0f;
}

void UMyBondageLifeSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(
			this, &UMyBondageLifeSessionSubsystem::HandleNetworkFailure);
	}
}

void UMyBondageLifeSessionSubsystem::Deinitialize()
{
	if (GEngine && NetworkFailureHandle.IsValid())
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		NetworkFailureHandle.Reset();
	}

	StopClientWatchdog();

	Super::Deinitialize();
}

void UMyBondageLifeSessionSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	if (!bInSession || bHosting)
	{
		return;
	}

	UE_LOG(LogMyBondageLife, Warning, TEXT("Session: network failure (%d) '%s' - handling connection loss."),
		static_cast<int32>(FailureType), *ErrorString);

	// 房主主动关闭连接（退出房间/关游戏）时不要重连，直接回菜单。
	if (FailureType == ENetworkFailure::FailureReceived)
	{
		UE_LOG(LogMyBondageLife, Log, TEXT("Session: host closed the connection, leaving the room."));
		EndReconnect(false);
		bLeavePending = true;
		return;
	}

	if (bClientEverConnected && !ReconnectAddress.IsEmpty())
	{
		BeginReconnect();
		return;
	}

	// Leaving from inside the engine's failure handling is unsafe; the watchdog does
	// it on the next tick.
	bLeavePending = true;
}

void UMyBondageLifeSessionSubsystem::BeginReconnect()
{
	if (bReconnecting || ReconnectAddress.IsEmpty())
	{
		return;
	}
	bReconnecting = true;
	bReconnectTravelIssued = false;
	bLeavePending = false;
	ReconnectElapsed = 0.0f;
	ReconnectAttemptTimer = 0.0f;
	ReconnectStartedAtSeconds = FPlatformTime::Seconds();
	ReconnectLastAttemptSeconds = 0.0;
	ReconnectShownSeconds = -1;

	if (APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr)
	{
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		PC->SetInputMode(FInputModeUIOnly());
		PC->bShowMouseCursor = true;
	}

	UE_LOG(LogMyBondageLife, Warning, TEXT("Session: connection lost, reconnecting to '%s' for %.0f s."),
		*ReconnectAddress, ReconnectWindowSeconds);

	ShowReconnectOverlay(TEXT("连接中断，正在重连…"));
	AttemptReconnect();
}

void UMyBondageLifeSessionSubsystem::AttemptReconnect()
{
	if (!bReconnecting || ReconnectAddress.IsEmpty())
	{
		return;
	}

	UE_LOG(LogMyBondageLife, Warning, TEXT("Session: reconnect attempt at %.1f s."), ReconnectElapsed);

	APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	if (!PC && GEngine && GetWorld())
	{
		PC = GEngine->GetFirstLocalPlayerController(GetWorld());
	}
	if (!PC)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Session: reconnect attempt skipped, no local player controller yet."));
		return;
	}

	bReconnectTravelIssued = true;
	ReconnectLastAttemptSeconds = FPlatformTime::Seconds();
	UpdateReconnectOverlay(FString::Printf(TEXT("正在重连（剩余 %d 秒）…"),
		FMath::Max(0, FMath::CeilToInt(ReconnectWindowSeconds - ReconnectElapsed))));
	PC->ClientTravel(ReconnectAddress, ETravelType::TRAVEL_Absolute);
}

void UMyBondageLifeSessionSubsystem::EndReconnect(bool bSuccess)
{
	bReconnecting = false;
	bReconnectTravelIssued = false;
	ReconnectElapsed = 0.0f;
	ReconnectAttemptTimer = 0.0f;
	ReconnectShownSeconds = -1;
	HideReconnectOverlay();

	if (APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr)
	{
		PC->SetIgnoreMoveInput(false);
		PC->ResetIgnoreLookInput();
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
	}

	if (bSuccess)
	{
		bClientEverConnected = true;
		bLeavePending = false;
		UE_LOG(LogMyBondageLife, Log, TEXT("Session: reconnected to the room."));
		if (APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr)
		{
			PC->ClientMessage(TEXT("已重新连接"));
		}
	}
}

void UMyBondageLifeSessionSubsystem::NotifyConnectionLost()
{
	if (!bInSession || bHosting)
	{
		return;
	}
	if (ReconnectAddress.IsEmpty())
	{
		LeaveRoom();
		return;
	}
	BeginReconnect();
}

void UMyBondageLifeSessionSubsystem::ShowReconnectOverlay(const FString& Message)
{
	if (!GEngine || !GEngine->GameViewport)
	{
		return;
	}

	if (!ReconnectOverlay.IsValid())
	{
		SAssignNew(ReconnectOverlay, SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SImage)
				.Visibility(EVisibility::HitTestInvisible)
				.ColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f))
			]
			+ SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SAssignNew(ReconnectOverlayText, STextBlock)
					.Text(FText::FromString(Message))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.95f, 1.0f)))
					.Font(MyBondageLifeUI::Font(30))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(FMargin(0.0f, 24.0f, 0.0f, 0.0f))
				[
					SNew(SBox)
					.WidthOverride(180.0f)
					.HeightOverride(48.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.OnClicked(FOnClicked::CreateUObject(this, &UMyBondageLifeSessionSubsystem::HandleCancelReconnect))
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("取消重连")))
							.ColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.95f, 1.0f)))
							.Font(MyBondageLifeUI::Font(22))
						]
					]
				]
			];
		GEngine->GameViewport->AddViewportWidgetContent(ReconnectOverlay.ToSharedRef(), 90);
	}
	else
	{
		UpdateReconnectOverlay(Message);
	}
}

void UMyBondageLifeSessionSubsystem::UpdateReconnectOverlay(const FString& Message)
{
	if (ReconnectOverlayText.IsValid())
	{
		ReconnectOverlayText->SetText(FText::FromString(Message));
	}
}

void UMyBondageLifeSessionSubsystem::HideReconnectOverlay()
{
	if (ReconnectOverlay.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(ReconnectOverlay.ToSharedRef());
	}
	ReconnectOverlay.Reset();
	ReconnectOverlayText.Reset();
	ReconnectScreenshotBrush.Reset();
	if (ReconnectScreenshot)
	{
		ReconnectScreenshot->RemoveFromRoot();
		ReconnectScreenshot = nullptr;
	}
}

UTexture2D* UMyBondageLifeSessionSubsystem::CaptureReconnectScreenshot()
{
	if (!GEngine || !GEngine->GameViewport || !GEngine->GameViewport->Viewport)
	{
		return nullptr;
	}
	FViewport* Viewport = GEngine->GameViewport->Viewport;
	TArray<FColor> Pixels;
	if (!Viewport->ReadPixels(Pixels) || Pixels.Num() == 0)
	{
		return nullptr;
	}
	const FIntPoint Size = Viewport->GetSizeXY();
	if (Size.X <= 0 || Size.Y <= 0)
	{
		return nullptr;
	}

	UTexture2D* Texture = UTexture2D::CreateTransient(Size.X, Size.Y, PF_B8G8R8A8);
	if (!Texture)
	{
		return nullptr;
	}
	Texture->SRGB = true;
	FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
	void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
	Mip.BulkData.Unlock();
	Texture->UpdateResource();
	Texture->AddToRoot();
	return Texture;
}

FReply UMyBondageLifeSessionSubsystem::HandleCancelReconnect()
{
	if (!bReconnecting)
	{
		return FReply::Handled();
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Session: reconnect cancelled by the player."));
	if (UMyBondageLifeAudioSubsystem* Audio = GetGameInstance()->GetSubsystem<UMyBondageLifeAudioSubsystem>())
	{
		Audio->PlayUIButtonClick();
	}
	EndReconnect(false);
	LeaveRoom();
	return FReply::Handled();
}
