// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MyBondageLifeLanTypes.h"
#include "MyBondageLifeServerRoom.h"
#include "MyBondageLifeSessionSubsystem.generated.h"

/**
 *  Owns the LAN "room" the player is currently in.
 *
 *  Hosting starts a listen server on the current map and begins announcing the
 *  room on the LAN. Joining performs a ClientTravel straight to the announced
 *  endpoint. No backend is involved yet - this is the piece the future account
 *  and relay service will sit on top of.
 *
 *  Lives on the GameInstance so the state survives ServerTravel/ClientTravel.
 */

/** 房间信息（创建/修改时使用）。 */
USTRUCT(BlueprintType)
struct FMyBondageLifeRoomSettings
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite) FString Name;
	UPROPERTY(BlueprintReadWrite) FString MapName = TEXT("Lvl_ThirdPerson");
	UPROPERTY(BlueprintReadWrite) FString Description;
	UPROPERTY(BlueprintReadWrite) FString Password;
	UPROPERTY(BlueprintReadWrite) FString Language = TEXT("zh");
	UPROPERTY(BlueprintReadWrite) int32 MaxPlayers = 8;
	UPROPERTY(BlueprintReadWrite) FString Admins;
	UPROPERTY(BlueprintReadWrite) FString Whitelist;
	UPROPERTY(BlueprintReadWrite) FString Blacklist;
	/** 0 = all, 1 = admins only, 2 = admins + whitelist */
	UPROPERTY(BlueprintReadWrite) int32 VisitMode = 0;
};
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static constexpr int32 DefaultGamePort = 7777;
	static constexpr int32 DefaultMaxPlayers = 8;

	static const TCHAR* DefaultRoomMapName() { return TEXT("Lvl_ThirdPerson"); }
	static FString FindRoomMapPackage(const FString& MapName);

	/** Opens the configured map as a listen server and starts announcing the room. */
	UFUNCTION(BlueprintCallable, Category = "LAN|Session")
	bool HostRoom(const FString& InRoomName);

	/** 创建前设置房间信息（LAN/EOS 共用）。 */
	void SetRoomSettings(const FMyBondageLifeRoomSettings& InSettings) { RoomSettings = InSettings; }
	const FMyBondageLifeRoomSettings& GetRoomSettings() const { return RoomSettings; }
	void UpdateHostedRoomSettings(const FMyBondageLifeRoomSettings& Settings, bool bChangePassword,
		TFunction<void(const FText& Error)> OnDone);
	uint32 GetRoomInfoRevision() const { return RoomInfoRevision; }
	const FString& GetRoomDescription() const { return RoomDescription; }
	void SetRoomDescription(const FString& InDescription) { RoomDescription = InDescription; }

	/** Travels to a discovered room. */
	UFUNCTION(BlueprintCallable, Category = "LAN|Session")
	bool JoinRoom(const FMyBondageLifeRoomInfo& Room);

	/** Opens the current map as an EOS listen server and registers the room on the backend. */
	UFUNCTION(BlueprintCallable, Category = "EOS|Session")
	bool HostRoomWithEOS(const FString& InRoomName, const FString& HostPuid);

	/** Connects to a backend room through EOS P2P. */
	UFUNCTION(BlueprintCallable, Category = "EOS|Session")
	bool JoinServerRoom(const FMyBondageLifeServerRoom& Room);

	/** Stops hosting/announcing and returns to the same map as a plain client. */
	UFUNCTION(BlueprintCallable, Category = "LAN|Session")
	void LeaveRoom();


	bool IsInSession() const { return bInSession; }

	UFUNCTION(BlueprintPure, Category = "LAN|Session")
	bool IsHosting() const { return bHosting; }
	bool IsHostingEOS() const { return bHostingEOS; }
	bool IsDedicatedRoomOwner() const;
	bool IsDedicatedConnection() const { return bInSession && bDedicatedConnection; }
	bool GetDedicatedWriteContext(FString& OutInstanceId, int32& OutGeneration, uint64& OutJoinSerial) const;
	const FString& GetDedicatedMapName() const { return DedicatedMapName; }
	void HandleStaleDedicatedWrite(uint64 RequestJoinSerial);
	const FString& GetCurrentRoomId() const { return RoomId; }

	/** 客户端发现房主长时间无响应时调用：进入 30 秒自动重连。 */
	void NotifyConnectionLost();

	/** "ip:port" of the room we are in (our own address when hosting). */
	UFUNCTION(BlueprintPure, Category = "LAN|Session")
	FString GetHostEndpoint() const;

	UFUNCTION(BlueprintPure, Category = "LAN|Session")
	FString GetRoomName() const { return RoomName; }

	UFUNCTION(BlueprintPure, Category = "LAN|Session")
	int32 GetGamePort() const { return GamePort; }

	/** Players currently in the room, read from the replicated game state. */
	UFUNCTION(BlueprintPure, Category = "LAN|Session")
	int32 GetPlayerCount() const;

	/** Player cap of the room we are in. */
	UFUNCTION(BlueprintPure, Category = "LAN|Session")
	int32 GetMaxPlayers() const { return MaxPlayers; }

	/** 房间展示用：语言与访问模式。 */
	void SetJoinedRoomInfo(const FString& InName, int32 InMax) { RoomName = InName; MaxPlayers = InMax; }

	void SetRoomDisplayMeta(const FString& InLanguage, int32 InVisitMode) { RoomLanguage = InLanguage; RoomVisitMode = InVisitMode; }
	FString GetRoomLanguage() const { return RoomLanguage; }
	void SetRoomOwnerInfo(const FString& InHost, const FString& InAdmins) { RoomHostAccount = InHost; RoomAdminsCsv = InAdmins; }
	FString GetRoomHostAccount() const { return RoomHostAccount; }
	FString GetRoomAdminsCsv() const { return RoomAdminsCsv; }
	int32 GetRoomVisitMode() const { return RoomVisitMode; }

	/** Best guess at this machine's LAN IPv4 address; falls back to 127.0.0.1. */
	static FString ResolveLocalIPv4();

private:

	/** Runs after the listen-server travel to publish the room to the backend. */
	void CreatePendingRoom();
	void AnnounceLanRoom();
	void ApplyHostedRoomSettings(const FMyBondageLifeRoomSettings& Settings);

	/**
	 *  Client-side watchdog: when the host disappears without telling us (process
	 *  killed, crash), the connection dies and this returns us to the main menu.
	 */
	void StartClientWatchdog();
	void StopClientWatchdog();

	/** Engine-level "connection lost" notifications (host killed, timeout, ...). */
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);

	FDelegateHandle NetworkFailureHandle;

	/** Set by HandleNetworkFailure; the watchdog performs the actual leave. */
	bool bLeavePending = false;

	/** 掉线后 30 秒内自动尝试回到同一个房主。 */
	bool bReconnecting = false;
	bool bReconnectTravelIssued = false;
	FString ReconnectAddress;
	float ReconnectElapsed = 0.0f;
	float ReconnectAttemptTimer = 0.0f;
	double ReconnectStartedAtSeconds = 0.0;
	double ReconnectLastAttemptSeconds = 0.0;
	int32 ReconnectShownSeconds = -1;
	void BeginReconnect();
	void AttemptReconnect();
	void EndReconnect(bool bSuccess);
	FReply HandleCancelReconnect();

	void ShowReconnectOverlay(const FString& Message);
	void UpdateReconnectOverlay(const FString& Message);
	void HideReconnectOverlay();
	TSharedPtr<class SWidget> ReconnectOverlay;
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> ReconnectScreenshot;
	TSharedPtr<struct FSlateBrush> ReconnectScreenshotBrush;
	class UTexture2D* CaptureReconnectScreenshot();
	TSharedPtr<class STextBlock> ReconnectOverlayText;

	static constexpr float ReconnectWindowSeconds = 45.0f;
	static constexpr float ReconnectAttemptSeconds = 5.0f;

	FTSTicker::FDelegateHandle ClientWatchdogHandle;
	bool bClientEverConnected = false;
	float ClientDisconnectSeconds = 0.0f;

	bool bInSession = false;
	bool bHosting = false;
	bool bDedicatedConnection = false;
	FString DedicatedInstanceId;
	FString DedicatedMapName;
	int32 DedicatedGeneration = 0;
	uint64 DedicatedJoinSerial = 0;
	bool bHostingEOS = false;
	uint32 RoomInfoRevision = 1;
	FString RoomDescription;

	FString RoomId;
	FString RoomName;

	FMyBondageLifeRoomSettings RoomSettings;
	FString HostIp;
	int32 GamePort = DefaultGamePort;
	int32 MaxPlayers = DefaultMaxPlayers;
	FString RoomLanguage = TEXT("zh");
	FString RoomHostAccount;
	FString RoomAdminsCsv;
	int32 RoomVisitMode = 0;

	FString PendingHostPuid;
	FString PendingMapName;
	FTimerHandle PendingRoomTimer;

	/** 托管前若存在未完成的连接，用它延迟重试。 */
	FTimerHandle RehostTimer;
};
