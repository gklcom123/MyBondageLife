// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyBondageLifeRoomSubsystem.h"

#include "Engine/NetConnection.h"
#include "UI/MyBondageLifeUIStyle.h"

#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Core/MyBondageLifeEOSSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/NetworkVersion.h"
#include "Misc/Parse.h"
#include "MyBondageLife.h"
#include "Network/MyBondageLifeSessionSubsystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	constexpr float RoomRequestTimeoutSeconds = 8.0f;
	constexpr float HeartbeatIntervalSeconds = 10.0f;

	void WriteRoomSettings(FJsonObject& Payload, const FMyBondageLifeRoomSettings& Settings, bool bWritePassword)
	{
		Payload.SetStringField(TEXT("description"), Settings.Description);
		Payload.SetStringField(TEXT("language"), Settings.Language.IsEmpty() ? TEXT("zh") : Settings.Language);
		if (bWritePassword)
		{
			Payload.SetStringField(TEXT("password"), Settings.Password);
		}
		const auto WriteList = [&Payload](const TCHAR* Field, const FString& Csv)
		{
			TArray<FString> Parts;
			Csv.ParseIntoArray(Parts, TEXT(","), true);
			TArray<TSharedPtr<FJsonValue>> Values;
			for (FString& Part : Parts)
			{
				Part.TrimStartAndEndInline();
				if (!Part.IsEmpty())
				{
					Values.Add(MakeShared<FJsonValueString>(MoveTemp(Part)));
				}
			}
			Payload.SetArrayField(Field, Values);
		};
		WriteList(TEXT("admins"), Settings.Admins);
		WriteList(TEXT("whitelist"), Settings.Whitelist);
		WriteList(TEXT("blacklist"), Settings.Blacklist);
		Payload.SetStringField(TEXT("visitMode"), Settings.VisitMode == 2 ? TEXT("admin_whitelist")
			: Settings.VisitMode == 1 ? TEXT("admin") : TEXT("all"));
	}
}

void UMyBondageLifeRoomSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	ConnectingTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UMyBondageLifeRoomSubsystem::TickConnectingOverlay),
		0.25f);

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->OnRoomClosed.AddUObject(this, &UMyBondageLifeRoomSubsystem::HandleRoomClosed);
		}
	}
}

void UMyBondageLifeRoomSubsystem::Deinitialize()
{
	bShuttingDown = true;
	UE_LOG(LogMyBondageLife, Log, TEXT("Connect: hide (deinit)"));
	HideConnectingOverlay();
	FTSTicker::GetCoreTicker().RemoveTicker(ConnectingTickerHandle);

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->OnRoomClosed.RemoveAll(this);
		}
	}

	StopHeartbeat();
	Super::Deinitialize();
}

void UMyBondageLifeRoomSubsystem::RefreshRooms()
{
	SendRequest(IsDedicatedPreviewEnabled() ? TEXT("/rooms?capabilities=dedicated") : TEXT("/rooms"), TEXT("GET"), nullptr,
		[this](bool bSuccess, int32 StatusCode, const FString& Body)
		{
			if (bSuccess)
			{
				HandleRoomsResponse(StatusCode, Body);
			}
			else
			{
				OnRoomListFailed.Broadcast(MakeErrorText(StatusCode, Body));
			}
		});
}

bool UMyBondageLifeRoomSubsystem::IsDedicatedPreviewEnabled()
{
	if (IsDedicatedLocalPreviewEnabled()) { return true; }
	bool bPublicEnabled = false;
	GConfig->GetBool(TEXT("MyBondageLifeDedicated"), TEXT("bPublicEnabled"), bPublicEnabled, GGameIni);
	return bPublicEnabled && UMyBondageLifeAccountSubsystem::GetServerUrl().StartsWith(TEXT("https://"));
}

bool UMyBondageLifeRoomSubsystem::IsDedicatedLocalPreviewEnabled()
{
#if UE_BUILD_SHIPPING
	return false;
#else
	int32 Port = 0;
	return FParse::Value(FCommandLine::Get(), TEXT("MBLLocalRoomApiPort="), Port) && Port > 0 && Port <= 65535;
#endif
}

void UMyBondageLifeRoomSubsystem::RequestDedicated(const FString& Path, const FString& Verb,
	const TSharedPtr<FJsonObject>& Body, TFunction<void(const FText&, const TSharedPtr<FJsonObject>&)> OnDone)
{
	if (!IsDedicatedPreviewEnabled())
	{
		OnDone(FText::FromString(TEXT("自建服联调入口未启用")), nullptr);
		return;
	}
	SendRequest(TEXT("/dedicated-rooms/") + Path, Verb, Body,
		[OnDone = MoveTemp(OnDone)](bool bSuccess, int32 StatusCode, const FString& Response)
		{
			TSharedPtr<FJsonObject> Result;
			if (!bSuccess)
			{
				OnDone(MakeErrorText(StatusCode, Response), nullptr);
			}
			else if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response), Result) || !Result)
			{
				OnDone(FText::FromString(TEXT("无法读取服务器响应")), nullptr);
			}
			else
			{
				OnDone(FText::GetEmpty(), Result);
			}
		});
}

void UMyBondageLifeRoomSubsystem::UpdateDedicatedSettings(const FString& RoomId,
	const FMyBondageLifeRoomSettings& Settings, bool bChangePassword, TFunction<void(const FText&)> OnDone)
{
	FGuid ParsedId;
	if (!IsDedicatedPreviewEnabled() || !FGuid::Parse(RoomId, ParsedId))
	{
		OnDone(FText::FromString(TEXT("无法修改该自建房间的设置")));
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("name"), Settings.Name);
	if (!Settings.MapName.IsEmpty())
	{
		Payload->SetStringField(TEXT("mapName"), Settings.MapName);
	}
	Payload->SetNumberField(TEXT("maxPlayers"), Settings.MaxPlayers);
	WriteRoomSettings(*Payload, Settings, bChangePassword);
	SendRequest(TEXT("/rooms/") + RoomId, TEXT("PATCH"), Payload,
		[OnDone = MoveTemp(OnDone)](bool bSuccess, int32 StatusCode, const FString& Response)
		{
			OnDone(bSuccess ? FText::GetEmpty() : MakeErrorText(StatusCode, Response));
		});
}

void UMyBondageLifeRoomSubsystem::CreateRoom(const FString& InRoomName, const FString& InHostPuid, const FString& InMapName, int32 InMaxPlayers, const FMyBondageLifeRoomSettings& InSettings)
{
	HostedRoomSettings = InSettings;
	if (bRequestInFlight || InHostPuid.IsEmpty())
	{
		return;
	}

	HostedRoomName = InRoomName;
	HostedRoomPuid = InHostPuid;
	HostedRoomMap = InMapName;
	HostedRoomMaxPlayers = InMaxPlayers;

	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("name"), InRoomName);
	Payload->SetStringField(TEXT("hostPuid"), InHostPuid);
	Payload->SetStringField(TEXT("socketName"), TEXT("GameSocket"));
	Payload->SetStringField(TEXT("mapName"), InMapName);
	if (bExplicitEos)
	{
		Payload->SetStringField(TEXT("hostingMode"), TEXT("eos"));
		bExplicitEos = false;
	}
	Payload->SetNumberField(TEXT("playerCount"), 1);
	Payload->SetNumberField(TEXT("maxPlayers"), InSettings.MaxPlayers > 0 ? InSettings.MaxPlayers : InMaxPlayers);
	WriteRoomSettings(*Payload, InSettings, !InSettings.Password.IsEmpty());

	bRequestInFlight = true;
	SendRequest(TEXT("/rooms"), TEXT("POST"), Payload,
		[this](bool bSuccess, int32 StatusCode, const FString& Body)
		{
			bRequestInFlight = false;
			if (!bSuccess)
			{
				OnRoomsFailed.Broadcast(MakeErrorText(StatusCode, Body));
				return;
			}
			HandleCreateResponse(StatusCode, Body);
		});
}

void UMyBondageLifeRoomSubsystem::UpdateHostedRoom(const FMyBondageLifeRoomSettings& Settings, bool bChangePassword,
	TFunction<void(const FText&, const FMyBondageLifeRoomSettings&)> OnDone)
{
	const FString Id = HostedRoomId;
	if (Id.IsEmpty() || bRequestInFlight)
	{
		OnDone(FText::FromString(TEXT("房间正在登记，请稍后再试")), {});
		return;
	}

	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("name"), Settings.Name);
	Payload->SetNumberField(TEXT("maxPlayers"), Settings.MaxPlayers);
	WriteRoomSettings(*Payload, Settings, bChangePassword);

	SendRequest(FString::Printf(TEXT("/rooms/%s"), *Id), TEXT("PATCH"), Payload,
		[WeakThis = TWeakObjectPtr<UMyBondageLifeRoomSubsystem>(this), Id, Settings, OnDone = MoveTemp(OnDone)]
		(bool bSuccess, int32 Status, const FString& Body)
		{
			auto* Self = WeakThis.Get();
			if (!Self || Self->HostedRoomId != Id)
			{
				OnDone(FText::FromString(TEXT("房间已变更，请重新打开房间信息")), {});
				return;
			}
			if (!bSuccess)
			{
				OnDone(MakeErrorText(Status, Body), {});
				return;
			}

			TSharedPtr<FJsonObject> Root;
			const TSharedPtr<FJsonObject>* RoomObject = nullptr;
			FMyBondageLifeServerRoom Room;
			if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Root) || !Root
				|| !Root->TryGetObjectField(TEXT("room"), RoomObject) || !RoomObject
				|| !ParseRoom(*RoomObject, Room) || Room.RoomId != Id)
			{
				OnDone(FText::FromString(TEXT("无法读取房间更新结果")), {});
				return;
			}

			FMyBondageLifeRoomSettings Saved = Settings;
			Saved.Name = Room.RoomName;
			Saved.Description = Room.Description;
			Saved.MaxPlayers = Room.MaxPlayers;
			Saved.Language = Room.Language;
			Saved.VisitMode = Room.VisitMode == TEXT("admin_whitelist") ? 2 : Room.VisitMode == TEXT("admin") ? 1 : 0;
			Saved.Admins = FString::Join(Room.Admins, TEXT(","));
			Saved.Whitelist = FString::Join(Room.Whitelist, TEXT(","));
			Saved.Blacklist = FString::Join(Room.Blacklist, TEXT(","));
			Self->HostedRoomSettings = Saved;
			Self->HostedRoomName = Saved.Name;
			Self->HostedRoomMaxPlayers = Saved.MaxPlayers;
			if (auto* Entry = Self->CachedRooms.FindByPredicate([&Id](const auto& Item) { return Item.RoomId == Id; }))
			{
				*Entry = Room;
			}
			else
			{
				Self->CachedRooms.Add(Room);
			}
			OnDone(FText::GetEmpty(), Saved);
			Self->OnRoomsUpdated.Broadcast(Self->CachedRooms);
			Self->RefreshRooms();
		});
}

void UMyBondageLifeRoomSubsystem::JoinRoom(const FString& RoomId, const FString& Password)
{
	if (bRequestInFlight || RoomId.IsEmpty())
	{
		return;
	}

	const int32 Generation = ++JoinGeneration;
	bRequestInFlight = true;
	JoiningRoomId = RoomId;
	bJoiningDedicated = false;

	bTravelStarted = false;
	ConnectStartedSeconds = FPlatformTime::Seconds();
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UWorld* World = GameInstance->GetWorld())
		{
			MenuMapName = World->GetMapName();
		}
	}
	ShowConnectingOverlay(FText::FromString(TEXT("正在进入房间…")));

	TSharedPtr<FJsonObject> JoinBody = MakeShared<FJsonObject>();
	if (!Password.IsEmpty()) { JoinBody->SetStringField(TEXT("password"), Password); }
	const FString Challenge = IsDedicatedPreviewEnabled() ? FGuid::NewGuid().ToString(EGuidFormats::Digits) : FString();
	if (!Challenge.IsEmpty())
	{
		JoinBody->SetStringField(TEXT("challenge"), Challenge);
		JoinBody->SetStringField(TEXT("networkCompatibility"), FString::Printf(TEXT("%u"), FNetworkVersion::GetLocalNetworkVersion()));
		JoinBody->SetStringField(TEXT("buildVersion"), FNetworkVersion::GetProjectVersion());
	}
	SendRequest(FString::Printf(TEXT("/rooms/%s/join"), *RoomId), TEXT("POST"), JoinBody,
		[this, Generation, Challenge](bool bSuccess, int32 StatusCode, const FString& Body)
		{
			if (Generation != JoinGeneration)
			{
				// Cancelled or superseded by a newer join.
				return;
			}

			bRequestInFlight = false;
			if (!bSuccess)
			{
				UE_LOG(LogMyBondageLife, Log, TEXT("Connect: hide (join http failed)"));
				HideConnectingOverlay();
				OnRoomsFailed.Broadcast(MakeErrorText(StatusCode, Body));
				return;
			}
			HandleJoinResponse(Body, Challenge);
		});
}

void UMyBondageLifeRoomSubsystem::CancelJoin()
{
	++JoinGeneration;
	UE_LOG(LogMyBondageLife, Log, TEXT("Connect: hide (CancelJoin)"));
	bRequestInFlight = false;
	HideConnectingOverlay();

	// 清掉未完成的 travel，否则世界会停留在 Client（之后无法创建房间）。
	if (UWorld* World = GetWorld())
	{
		if (GEngine)
		{
			GEngine->CancelPending(World);
		}
	}

	JoiningRoomId.Reset();
	bTravelStarted = false;

	// 失败后若世界仍停留在 Client，回到菜单世界（standalone），否则无法再创建房间。
	if (UWorld* World = GetWorld())
	{
		if (World->GetNetMode() == NM_Client)
		{
			if (APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Connect: leaving client world back to menu (%s)"), *MenuMapName);
				PC->ClientTravel(MenuMapName.IsEmpty() ? FString(TEXT("/Game/ThirdPerson/Lvl_ThirdPerson")) : MenuMapName, ETravelType::TRAVEL_Absolute);
			}
		}
	}
}

void UMyBondageLifeRoomSubsystem::ShowConnectingOverlay(const FText& Text)
{
	if (!GEngine || !GEngine->GameViewport)
	{
		return;
	}

	if (!ConnectingOverlay.IsValid())
	{
		SAssignNew(ConnectingTextBlock, STextBlock)
			.Text(Text)
			.ColorAndOpacity(FSlateColor(FLinearColor::White))
			.Font(MyBondageLifeUI::LoadUIFont()
				? FSlateFontInfo(MyBondageLifeUI::LoadUIFont(), 32)
				: FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 32))
			.Justification(ETextJustify::Center);

		ConnectingOverlay = SNew(SBorder)
			.Visibility(EVisibility::Visible)
			.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f))
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					ConnectingTextBlock.ToSharedRef()
				]
			];

		GEngine->GameViewport->AddViewportWidgetContent(ConnectingOverlay.ToSharedRef(), 1000);
	}
	else
	{
		SetConnectingText(Text);
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Connect: overlay shown valid=%d text=%s"), ConnectingOverlay.IsValid() ? 1 : 0, *Text.ToString());

	bOverlayVisible = true;
}
void UMyBondageLifeRoomSubsystem::SetConnectingText(const FText& Text)
{
	if (ConnectingTextBlock.IsValid())
	{
		ConnectingTextBlock->SetText(Text);
	}
}

void UMyBondageLifeRoomSubsystem::HideConnectingOverlay()
{
	if (ConnectingOverlay.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(ConnectingOverlay.ToSharedRef());
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Connect: overlay hidden"));

	ConnectingOverlay.Reset();
	ConnectingTextBlock.Reset();
	bOverlayVisible = false;
	bTravelStarted = false;
}

bool UMyBondageLifeRoomSubsystem::TickConnectingOverlay(float DeltaSeconds)
{
	if (!bOverlayVisible)
	{
		return true;
	}

	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		return true;
	}

	UWorld* World = GameInstance->GetWorld();
	const double Now = FPlatformTime::Seconds();

	// 倒计时：等待框显示剩余秒数（总时长 45 秒）。
	{
		const int32 Remaining = FMath::Max(0, 45 - FMath::FloorToInt(static_cast<float>(Now - ConnectStartedSeconds)));
		if (Remaining != LastCountdownSeconds)
		{
			LastCountdownSeconds = Remaining;
			SetConnectingText(FText::FromString(FString::Printf(TEXT("正在进入房间… 剩余 %d 秒"), Remaining)));
		}
	}

if (bTravelStarted)
	{
		// Success: the client world is up and the local player exists.
		// 必须有 Pawn 才算真正进入（仅 NM_Client 会在 ClientTravel 刚开始时就成立，导致等待框一闪而过）。
		APlayerController* LocalPC = GameInstance->GetFirstLocalPlayerController();
	UNetDriver* Driver = World ? World->GetNetDriver() : nullptr;
	if (World && World->HasBegunPlay() && World->GetNetMode() == NM_Client
		&& Driver && Driver->ServerConnection
		&& Driver->ServerConnection->GetConnectionState() == USOCK_Open
		&& LocalPC && LocalPC->GetPawn())
		{
			HideConnectingOverlay();
			return true;
		}

		// Failure: travel bounced back to the menu without joining.
		if (World && World->HasBegunPlay() && World->GetNetMode() == NM_Standalone &&
			Now - TravelStartedSeconds > 8.0)
		{
			ReportUnreachable(JoiningRoomId);
			HideConnectingOverlay();
			OnRoomsFailed.Broadcast(FText::FromString(TEXT("\u8FDE\u63A5\u5931\u8D25\uFF0C\u8BF7\u91CD\u8BD5")));
			return true;
		}

		if (Now - TravelStartedSeconds > 45.0)
		{
			ReportUnreachable(JoiningRoomId);
			HideConnectingOverlay();
			if (GEngine && World)
			{
				GEngine->CancelPending(World);
			}
			OnRoomsFailed.Broadcast(FText::FromString(TEXT("\u8FDE\u63A5\u8D85\u65F6\uFF0C\u8BF7\u91CD\u8BD5")));
		}

		return true;
	}

	if (Now - ConnectStartedSeconds > 45.0)
	{
		ReportUnreachable(JoiningRoomId);
		CancelJoin();
		OnRoomsFailed.Broadcast(FText::FromString(TEXT("\u8FDE\u63A5\u8D85\u65F6\uFF0C\u8BF7\u91CD\u8BD5")));
	}

	return true;
}

void UMyBondageLifeRoomSubsystem::LeaveRoom()
{
	StopHeartbeat();

	HostedRoomName.Reset();
	HostedRoomPuid.Reset();
	HostedRoomMap.Reset();
	JoiningRoomId.Reset();

	if (HostedRoomId.IsEmpty())
	{
		return;
	}

	const FString RoomId = HostedRoomId;
	HostedRoomId.Reset();
	SendRequest(FString::Printf(TEXT("/rooms/%s"), *RoomId), TEXT("DELETE"), nullptr,
		[this](bool bSuccess, int32 StatusCode, const FString& Body)
		{
			if (!bSuccess)
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Rooms: 关闭房间失败（%d）"), StatusCode);
			}
		});
}

void UMyBondageLifeRoomSubsystem::SendRequest(const FString& Path, const FString& Verb,
	const TSharedPtr<FJsonObject>& Body, TFunction<void(bool, int32, const FString&)> OnDone)
{
	if (!OnDone || bShuttingDown)
	{
		return;
	}

	const FString Url = FString::Printf(TEXT("%s%s"), *UMyBondageLifeAccountSubsystem::GetServerUrl(), *Path);

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetHeader(TEXT("ngrok-skip-browser-warning"), TEXT("1"));
	Request->SetURL(Url);
	Request->SetVerb(Verb);
	Request->SetHeader(TEXT("Accept"), TEXT("application/json"));

	const FString Token = GetToken();
	if (!Token.IsEmpty())
	{
		Request->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("Bearer %s"), *Token));
	}

	if (Body.IsValid())
	{
		FString BodyText;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&BodyText);
		FJsonSerializer::Serialize(Body.ToSharedRef(), Writer);
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetContentAsString(BodyText);
	}
	else if (!Verb.Equals(TEXT("GET"), ESearchCase::IgnoreCase) &&
		!Verb.Equals(TEXT("HEAD"), ESearchCase::IgnoreCase))
	{
		// Fastify rejects POST/DELETE without a JSON content type, even for an empty body.
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetContentAsString(TEXT("{}"));
	}

	Request->SetTimeout(RoomRequestTimeoutSeconds);
	Request->OnProcessRequestComplete().BindLambda(
		[WeakThis = TWeakObjectPtr(this), OnDone = MoveTemp(OnDone)](
			FHttpRequestPtr HttpRequest, FHttpResponsePtr HttpResponse, bool bConnectedSuccessfully) mutable
		{
			const UMyBondageLifeRoomSubsystem* Self = WeakThis.Get();
			if (!Self || Self->bShuttingDown || !OnDone) { return; }
			TFunction<void(bool, int32, const FString&)> Completion = MoveTemp(OnDone);
			if (!bConnectedSuccessfully || !HttpResponse.IsValid())
			{
				Completion(false, 0, FString());
				return;
			}

			const int32 StatusCode = HttpResponse->GetResponseCode();
			Completion(StatusCode >= 200 && StatusCode < 300, StatusCode, HttpResponse->GetContentAsString());
		});

	if (!Request->ProcessRequest())
	{
		Request->OnProcessRequestComplete().ExecuteIfBound(Request, nullptr, false);
	}
}

void UMyBondageLifeRoomSubsystem::HandleRoomsResponse(int32 StatusCode, const FString& Body)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OnRoomListFailed.Broadcast(FText::FromString(TEXT("\u623F\u95F4\u5217\u8868\u6570\u636E\u65E0\u6CD5\u89E3\u6790")));
		return;
	}

	CachedRooms.Reset();

	const TArray<TSharedPtr<FJsonValue>>* RoomsArray = nullptr;
	if (Root->TryGetArrayField(TEXT("rooms"), RoomsArray) && RoomsArray)
	{
		for (const TSharedPtr<FJsonValue>& Value : *RoomsArray)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (Value.IsValid() && Value->TryGetObject(Object) && Object && Object->IsValid())
			{
				FMyBondageLifeServerRoom Room;
				if (ParseRoom(*Object, Room))
				{
					CachedRooms.Add(MoveTemp(Room));
				}
			}
		}
	}

	OnRoomsUpdated.Broadcast(CachedRooms);
}

void UMyBondageLifeRoomSubsystem::HandleCreateResponse(int32 StatusCode, const FString& Body)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OnRoomsFailed.Broadcast(FText::FromString(TEXT("\u623F\u95F4\u521B\u5EFA\u54CD\u5E94\u65E0\u6CD5\u89E3\u6790")));
		return;
	}

	const TSharedPtr<FJsonObject>* RoomObject = nullptr;
	if (!Root->TryGetObjectField(TEXT("room"), RoomObject) || !RoomObject || !RoomObject->IsValid())
	{
		OnRoomsFailed.Broadcast(FText::FromString(TEXT("\u623F\u95F4\u521B\u5EFA\u5931\u8D25")));
		return;
	}

	FMyBondageLifeServerRoom Room;
	if (!ParseRoom(*RoomObject, Room))
	{
		OnRoomsFailed.Broadcast(FText::FromString(TEXT("\u623F\u95F4\u521B\u5EFA\u54CD\u5E94\u7F3A\u5C11\u5B57\u6BB5")));
		return;
	}

	HostedRoomId = Room.RoomId;
	// 自己开的房间：房主永远是自己（覆盖之前加入别人房间时留下的值）。
	if (const UMyBondageLifeAccountSubsystem* Acc = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		CurrentRoomHostAccount = Acc->GetAccountName();
		UE_LOG(LogMyBondageLife, Log, TEXT("Rooms: hosting, hostAccount=[%s]"), *CurrentRoomHostAccount);
	}

	HostedRoomName = Room.RoomName;
	HostedRoomPuid = Room.HostPuid;
	HostedRoomMap = Room.MapName;
	HostedRoomMaxPlayers = Room.MaxPlayers;
	StartHeartbeat();

	UE_LOG(LogMyBondageLife, Log, TEXT("Rooms: 已创建房间 '%s'（%s）"), *Room.RoomName, *Room.RoomId);

	// Keep the open-room list in sync after an automatic re-open.
	RefreshRooms();
}

void UMyBondageLifeRoomSubsystem::HandleJoinResponse(const FString& Body, const FString& Challenge)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		HideConnectingOverlay();
		OnRoomsFailed.Broadcast(FText::FromString(TEXT("\u52A0\u5165\u623F\u95F4\u54CD\u5E94\u65E0\u6CD5\u89E3\u6790")));
		return;
	}

	const TSharedPtr<FJsonObject>* RoomObject = nullptr;
	if (!Root->TryGetObjectField(TEXT("room"), RoomObject) || !RoomObject || !RoomObject->IsValid())
	{
		HideConnectingOverlay();
		OnRoomsFailed.Broadcast(FText::FromString(TEXT("\u52A0\u5165\u623F\u95F4\u5931\u8D25")));
		return;
	}

	FMyBondageLifeServerRoom Room;
	if (!ParseRoom(*RoomObject, Room))
	{
		HideConnectingOverlay();
		OnRoomsFailed.Broadcast(FText::FromString(TEXT("\u52A0\u5165\u623F\u95F4\u54CD\u5E94\u7F3A\u5C11\u5B57\u6BB5")));
		return;
	}

	bJoiningDedicated = Room.bDedicated;
	if (Room.bDedicated)
	{
		Root->TryGetStringField(TEXT("endpoint"), Room.DedicatedEndpoint);
		Root->TryGetStringField(TEXT("ticket"), Room.JoinTicket);
		Root->TryGetStringField(TEXT("instanceId"), Room.DedicatedInstanceId);
		Root->TryGetNumberField(TEXT("generation"), Room.DedicatedGeneration);
		const TSharedPtr<FJsonObject>* Transport = nullptr;
		if (Root->TryGetObjectField(TEXT("transport"), Transport) && Transport && *Transport)
		{
			(*Transport)->TryGetStringField(TEXT("keyId"), Room.TransportKeyId);
			(*Transport)->TryGetStringField(TEXT("key"), Room.TransportKey);
		}
		Room.JoinChallenge = Challenge;
		if (Room.JoinTicket.IsEmpty() || Room.JoinChallenge.IsEmpty()
			|| Room.DedicatedInstanceId.IsEmpty() || Room.DedicatedGeneration <= 0)
		{
			HideConnectingOverlay();
			OnRoomsFailed.Broadcast(FText::FromString(TEXT("自建房间未返回有效入场凭证")));
			return;
		}
	}

	// Keep the overlay up through ClientTravel and the map load; it is hidden
	// once the client world is actually running.
	bTravelStarted = true;
	TravelStartedSeconds = FPlatformTime::Seconds();
	SetConnectingText(FText::FromString(TEXT("\u6B63\u5728\u8FDB\u5165\u623F\u95F4\u2026")));

	CurrentRoomHostAccount = Room.HostAccount;
	UE_LOG(LogMyBondageLife, Log, TEXT("Rooms: joined hostAccount=[%s]"), *CurrentRoomHostAccount);

	OnRoomJoined.Broadcast(Room);
}

void UMyBondageLifeRoomSubsystem::StartHeartbeat()
{
	StopHeartbeat();

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		GameInstance->GetTimerManager().SetTimer(
			HeartbeatTimer,
			FTimerDelegate::CreateUObject(this, &UMyBondageLifeRoomSubsystem::SendHeartbeat),
			HeartbeatIntervalSeconds,
			true);
	}
}

void UMyBondageLifeRoomSubsystem::StopHeartbeat()
{
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		GameInstance->GetTimerManager().ClearTimer(HeartbeatTimer);
	}
}

void UMyBondageLifeRoomSubsystem::SendHeartbeat()
{
	if (HostedRoomId.IsEmpty())
	{
		return;
	}

	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetNumberField(TEXT("playerCount"), GetPlayerCount());
	const FString CurrentPuid = GetCurrentHostPuid();
	if (!CurrentPuid.IsEmpty())
	{
		Payload->SetStringField(TEXT("hostPuid"), CurrentPuid);
	}
	if (!HostedRoomMap.IsEmpty())
	{
		Payload->SetStringField(TEXT("mapName"), HostedRoomMap);
	}
	Payload->SetStringField(TEXT("socketName"), TEXT("GameSocket"));

	SendRequest(FString::Printf(TEXT("/rooms/%s/heartbeat"), *HostedRoomId), TEXT("POST"), Payload,
		[this](bool bSuccess, int32 StatusCode, const FString& Body)
		{
			if (StatusCode == 404)
			{
				// The room expired or was removed. Re-open it immediately so the
				// advertised room matches the live P2P listener again. Keep the old
				// id so a failed create retries on the next heartbeat.
				UE_LOG(LogMyBondageLife, Warning, TEXT("Rooms: 房间已被服务端移除，自动重开"));
				ReopenHostedRoom();
			}
		});
}

void UMyBondageLifeRoomSubsystem::ReopenHostedRoom()
{
	if (HostedRoomName.IsEmpty() || HostedRoomPuid.IsEmpty() || HostedRoomMap.IsEmpty())
	{
		return;
	}
	if (bRequestInFlight)
	{
		return;
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Rooms: 自动重开房间 '%s'"), *HostedRoomName);
	CreateRoom(HostedRoomName, GetCurrentHostPuid(), HostedRoomMap, HostedRoomMaxPlayers, HostedRoomSettings);
}

void UMyBondageLifeRoomSubsystem::ReportUnreachable(const FString& RoomId)
{
	if (bJoiningDedicated)
	{
		return;
	}
	if (RoomId.IsEmpty())
	{
		return;
	}

	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("reason"), TEXT("p2p_timeout"));
	SendRequest(FString::Printf(TEXT("/rooms/%s/unreachable"), *RoomId), TEXT("POST"), Payload,
		[](bool bSuccess, int32 StatusCode, const FString& Body)
		{
			UE_LOG(LogMyBondageLife, Log, TEXT("Rooms: 上报不可达（%d）"), StatusCode);
		});
}

void UMyBondageLifeRoomSubsystem::HandleRoomClosed(const FString& RoomId, const FString& Reason)
{
	if (!HostedRoomId.IsEmpty() && RoomId == HostedRoomId)
	{
		if (Reason == TEXT("dedicated_start"))
		{
			StopHeartbeat();
			HostedRoomId.Reset();
			if (auto* Session = GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>())
			{
				Session->LeaveRoom();
			}
			return;
		}
		UE_LOG(LogMyBondageLife, Warning, TEXT("Rooms: 服务端关闭房间（%s），自动重开"), *Reason);
		ReopenHostedRoom();
	}
}

FString UMyBondageLifeRoomSubsystem::GetToken() const
{	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		if (const UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			return Account->GetToken();
		}
	}

	return FString();
}

FString UMyBondageLifeRoomSubsystem::GetCurrentHostPuid() const
{
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		if (const UMyBondageLifeEOSSubsystem* EOS = GameInstance->GetSubsystem<UMyBondageLifeEOSSubsystem>())
		{
			const FString Current = EOS->GetProductUserId();
			if (!Current.IsEmpty())
			{
				return Current;
			}
		}
	}

	return HostedRoomPuid;
}

int32 UMyBondageLifeRoomSubsystem::GetPlayerCount() const
{
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		if (const UMyBondageLifeSessionSubsystem* Session = GameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>())
		{
			return FMath::Max(1, Session->GetPlayerCount());
		}
	}

	return 1;
}

bool UMyBondageLifeRoomSubsystem::ParseRoom(const TSharedPtr<FJsonObject>& Object, FMyBondageLifeServerRoom& OutRoom)
{
	if (!Object.IsValid())
	{
		return false;
	}

	if (!Object->TryGetStringField(TEXT("id"), OutRoom.RoomId) || OutRoom.RoomId.IsEmpty())
	{
		return false;
	}

	Object->TryGetStringField(TEXT("name"), OutRoom.RoomName);
	Object->TryGetStringField(TEXT("hostPuid"), OutRoom.HostPuid);
	FString HostingMode;
	Object->TryGetStringField(TEXT("hostingMode"), HostingMode);
	OutRoom.bDedicated = HostingMode == TEXT("dedicated");
	Object->TryGetStringField(TEXT("endpoint"), OutRoom.DedicatedEndpoint);
	Object->TryGetStringField(TEXT("socketName"), OutRoom.SocketName);
	Object->TryGetStringField(TEXT("mapName"), OutRoom.MapName);
	Object->TryGetStringField(TEXT("version"), OutRoom.Version);
	Object->TryGetStringField(TEXT("hostAccount"), OutRoom.HostAccount);
	Object->TryGetStringField(TEXT("description"), OutRoom.Description);
	Object->TryGetStringField(TEXT("language"), OutRoom.Language);
	Object->TryGetStringField(TEXT("visitMode"), OutRoom.VisitMode);
	Object->TryGetBoolField(TEXT("hasPassword"), OutRoom.bHasPassword);
	Object->TryGetBoolField(TEXT("isFull"), OutRoom.bIsFull);
	{
		auto ReadArray = [Object](const TCHAR* Field, TArray<FString>& Out)
		{
			const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
			if (Object->TryGetArrayField(Field, Values) && Values)
			{
				for (const TSharedPtr<FJsonValue>& V : *Values) { FString S; if (V.IsValid() && V->TryGetString(S)) { Out.Add(S); } }
			}
		};
		ReadArray(TEXT("admins"), OutRoom.Admins);
		ReadArray(TEXT("whitelist"), OutRoom.Whitelist);
		ReadArray(TEXT("blacklist"), OutRoom.Blacklist);
	}

	double Number = 0.0;
	if (Object->TryGetNumberField(TEXT("playerCount"), Number))
	{
		OutRoom.CurrentPlayers = static_cast<int32>(Number);
	}
	if (Object->TryGetNumberField(TEXT("maxPlayers"), Number))
	{
		OutRoom.MaxPlayers = static_cast<int32>(Number);
	}

	const TSharedPtr<FJsonObject>* HostObject = nullptr;
	if (Object->TryGetObjectField(TEXT("host"), HostObject) && HostObject && HostObject->IsValid())
	{
		(*HostObject)->TryGetStringField(TEXT("characterName"), OutRoom.HostCharacterName);
		(*HostObject)->TryGetStringField(TEXT("account"), OutRoom.HostAccount);
		(*HostObject)->TryGetStringField(TEXT("accountName"), OutRoom.HostAccount);
	}

	return OutRoom.bDedicated ? IsDedicatedPreviewEnabled() : !OutRoom.HostPuid.IsEmpty();
}

FText UMyBondageLifeRoomSubsystem::MakeErrorText(int32 StatusCode, const FString& Body)
{
	FString ServerMessage;
	FString ErrorCode;

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
	if (FJsonSerializer::Deserialize(Reader, Root) && Root.IsValid())
	{
		const TSharedPtr<FJsonObject>* ErrorObject = nullptr;
		if (Root->TryGetObjectField(TEXT("error"), ErrorObject) && ErrorObject && ErrorObject->IsValid())
		{
			(*ErrorObject)->TryGetStringField(TEXT("message"), ServerMessage);
			(*ErrorObject)->TryGetStringField(TEXT("code"), ErrorCode);
		}
	}

	if (ErrorCode == TEXT("DEVICE_OFFLINE")) { return FText::FromString(TEXT("服务器设备离线，请先启动服务器程序")); }
	if (ErrorCode == TEXT("ROOM_STARTING")) { return FText::FromString(TEXT("服务器房间正在启动")); }
	if (ErrorCode == TEXT("VERSION_MISMATCH")) { return FText::FromString(TEXT("游戏与自建服务器版本不匹配，请更新到同一发行版本后重试")); }
	if (ErrorCode == TEXT("ROOM_STOPPED")) { return FText::FromString(TEXT("服务器房间已关闭或尚未就绪")); }
	if (ErrorCode == TEXT("ROOM_FULL")) { return FText::FromString(TEXT("房间已满")); }
	if (ErrorCode == TEXT("ROOM_RUNNING")) { return FText::FromString(TEXT("房间运行中，关停后才能更换地图")); }
	if (ErrorCode == TEXT("PAIRING_NOT_CLAIMED")) { return FText::FromString(TEXT("设备尚未提交配对请求，请先在服务器电脑输入绑定码")); }

	if (StatusCode == 0)
	{
		return FText::FromString(TEXT("\u670D\u52A1\u5668\u65E0\u54CD\u5E94\uFF0C\u8BF7\u786E\u8BA4\u670D\u52A1\u5668\u5DF2\u542F\u52A8"));
	}
	if (StatusCode == 409)
	{
		return FText::FromString(TEXT("\u623F\u95F4\u5DF2\u6EE1\u5458\u6216\u4E0D\u53EF\u52A0\u5165"));
	}
	if (StatusCode == 404)
	{
		return FText::FromString(TEXT("\u623F\u95F4\u5DF2\u5173\u95ED"));
	}
	if (StatusCode == 401)
	{
		return FText::FromString(TEXT("\u767B\u5F55\u5DF2\u8FC7\u671F\uFF0C\u8BF7\u91CD\u65B0\u767B\u5F55"));
	}

	return FText::FromString(ServerMessage.IsEmpty()
		? FString::Printf(TEXT("\u623F\u95F4\u64CD\u4F5C\u5931\u8D25\uFF08HTTP %d\uFF09"), StatusCode)
		: ServerMessage);
}
void UMyBondageLifeRoomSubsystem::FetchRoomDetails(const FString& RoomId)
{
	if (RoomId.IsEmpty()) { return; }

	TWeakObjectPtr<UMyBondageLifeRoomSubsystem> WeakThis(this);
	SendRequest(FString::Printf(TEXT("/rooms/%s"), *RoomId), TEXT("GET"), nullptr,
		[WeakThis](bool bSuccess, int32 StatusCode, const FString& Body)
		{
			UMyBondageLifeRoomSubsystem* Self = WeakThis.Get();
			if (!Self || !bSuccess) { return; }

			TSharedPtr<FJsonObject> Root;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
			if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) { return; }

			const TSharedPtr<FJsonObject>* RoomObj = nullptr;
			if (Root->TryGetObjectField(TEXT("room"), RoomObj) && RoomObj)
			{
				FMyBondageLifeServerRoom Room;
				if (ParseRoom(*RoomObj, Room))
				{
					Self->OnRoomDetails.Broadcast(Room);
				}
			}
		});
}
void UMyBondageLifeRoomSubsystem::FetchMyRoomSettings(
	TFunction<void(const FText& Error, const FMyBondageLifeServerRoom* Room)> OnDone)
{
	TWeakObjectPtr<UMyBondageLifeRoomSubsystem> WeakThis(this);
	SendRequest(TEXT("/rooms/mine"), TEXT("GET"), nullptr,
		[WeakThis, OnDone = MoveTemp(OnDone)](bool bSuccess, int32 StatusCode, const FString& Body)
		{
			UMyBondageLifeRoomSubsystem* Self = WeakThis.Get();
			if (!Self) { return; }
			if (!bSuccess)
			{
				OnDone(MakeErrorText(StatusCode, Body), nullptr);
				return;
			}

			TSharedPtr<FJsonObject> Root;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
			if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
			{
				OnDone(FText::FromString(TEXT("房间设置数据无法解析")), nullptr);
				return;
			}

			const TSharedPtr<FJsonObject>* RoomObj = nullptr;
			if (!Root->TryGetObjectField(TEXT("room"), RoomObj) || !RoomObj || !RoomObj->IsValid())
			{
				const TSharedPtr<FJsonValue> RoomValue = Root->TryGetField(TEXT("room"));
				OnDone(RoomValue.IsValid() && RoomValue->IsNull()
					? FText::GetEmpty() : FText::FromString(TEXT("房间设置数据无法解析")), nullptr);
				return;
			}

			FMyBondageLifeServerRoom Room;
			(*RoomObj)->TryGetStringField(TEXT("name"), Room.RoomName);
			(*RoomObj)->TryGetStringField(TEXT("mapName"), Room.MapName);
			(*RoomObj)->TryGetStringField(TEXT("description"), Room.Description);
			(*RoomObj)->TryGetStringField(TEXT("language"), Room.Language);
			(*RoomObj)->TryGetStringField(TEXT("visitMode"), Room.VisitMode);
			(*RoomObj)->TryGetBoolField(TEXT("hasPassword"), Room.bHasPassword);
			double Number = 0.0;
			if ((*RoomObj)->TryGetNumberField(TEXT("maxPlayers"), Number)) { Room.MaxPlayers = static_cast<int32>(Number); }

			auto ReadArray = [RoomObj](const TCHAR* Field, TArray<FString>& Out)
			{
				const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
				if ((*RoomObj)->TryGetArrayField(Field, Values) && Values)
				{
					for (const TSharedPtr<FJsonValue>& V : *Values)
					{
						FString S;
						if (V.IsValid() && V->TryGetString(S)) { Out.Add(S); }
					}
				}
			};
			ReadArray(TEXT("admins"), Room.Admins);
			ReadArray(TEXT("whitelist"), Room.Whitelist);
			ReadArray(TEXT("blacklist"), Room.Blacklist);

			OnDone(FText::GetEmpty(), &Room);
			Self->OnMyRoomSettings.Broadcast(Room);
		});
}
