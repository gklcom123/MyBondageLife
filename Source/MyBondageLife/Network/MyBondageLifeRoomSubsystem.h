// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Network/MyBondageLifeSessionSubsystem.h"
#include "Containers/Ticker.h"
#include "Interfaces/IHttpRequest.h"
#include "MyBondageLifeServerRoom.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MyBondageLifeRoomSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeRoomsUpdated, const TArray<FMyBondageLifeServerRoom>&, Rooms);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeRoomsFailed, const FText&, ErrorMessage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeRoomJoined, const FMyBondageLifeServerRoom&, Room);

/**
 *  Talks to the room service: lists open rooms, creates the local room,
 *  heartbeats it while hosting and resolves join requests into EOS endpoints.
 *
 *  The token comes from the account subsystem; nothing here stores credentials.
 */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeRoomSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** GET /rooms; results arrive through OnRoomsUpdated / OnRoomListFailed. */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	void RefreshRooms();

	static bool IsDedicatedPreviewEnabled();
	static bool IsDedicatedLocalPreviewEnabled();
	void RequestDedicated(const FString& Path, const FString& Verb, const TSharedPtr<class FJsonObject>& Body,
		TFunction<void(const FText& Error, const TSharedPtr<FJsonObject>& Result)> OnDone);
	void ConfirmEosHosting() { bExplicitEos = true; }
	void UpdateDedicatedSettings(const FString& RoomId, const FMyBondageLifeRoomSettings& Settings, bool bChangePassword,
		TFunction<void(const FText& Error)> OnDone);

	/** POST /rooms and start the heartbeat once it succeeds. */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	void CreateRoom(const FString& InRoomName, const FString& InHostPuid, const FString& InMapName, int32 InMaxPlayers, const struct FMyBondageLifeRoomSettings& InSettings);

	/** POST /rooms/{id}/join; OnRoomJoined carries the host PUID to connect to. */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	void JoinRoom(const FString& RoomId, const FString& Password = FString());

	/** Abandons an in-flight join; a late response is ignored. */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	void CancelJoin();

	/** True while the persistent "connecting" overlay is on screen. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	bool IsConnecting() const { return bOverlayVisible; }

	/** DELETE /rooms/{id} and stop the heartbeat. */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	void LeaveRoom();

	UFUNCTION(BlueprintPure, Category = "Rooms")
	const TArray<FMyBondageLifeServerRoom>& GetRooms() const { return CachedRooms; }

	UFUNCTION(BlueprintPure, Category = "Rooms")
	bool IsBusy() const { return bRequestInFlight; }

	UPROPERTY(BlueprintAssignable, Category = "Rooms")
	FMyBondageLifeRoomsUpdated OnRoomsUpdated;

	UPROPERTY(BlueprintAssignable, Category = "Rooms")
	FMyBondageLifeRoomsFailed OnRoomListFailed;

	UPROPERTY(BlueprintAssignable, Category = "Rooms")
	FMyBondageLifeRoomsFailed OnRoomsFailed;

	UPROPERTY(BlueprintAssignable) FMyBondageLifeRoomJoined OnRoomDetails;

	/** GET /rooms/{id}：房主查看自己房间的完整信息（含名单）。 */
	void FetchRoomDetails(const FString& RoomId);

	/** GET /rooms/mine：按账号取最近保存的房间配置。 */
	void FetchMyRoomSettings(TFunction<void(const FText& Error, const FMyBondageLifeServerRoom* Room)> OnDone);
	void UpdateHostedRoom(const FMyBondageLifeRoomSettings& Settings, bool bChangePassword,
		TFunction<void(const FText& Error, const FMyBondageLifeRoomSettings& Saved)> OnDone);

	UPROPERTY(BlueprintAssignable) FMyBondageLifeRoomJoined OnMyRoomSettings;

	UPROPERTY(BlueprintAssignable, Category = "Rooms")
	FMyBondageLifeRoomJoined OnRoomJoined;

private:

	void SendRequest(const FString& Path, const FString& Verb, const TSharedPtr<class FJsonObject>& Body,
		TFunction<void(bool bSuccess, int32 StatusCode, const FString& Body)> OnDone);

	void HandleRoomsResponse(int32 StatusCode, const FString& Body);
	void HandleCreateResponse(int32 StatusCode, const FString& Body);
	void HandleJoinResponse(const FString& Body, const FString& Challenge);

	void StartHeartbeat();
	void StopHeartbeat();
	void SendHeartbeat();

	/** 最近一次创建房间使用的设置（重连/重建时复用）。 */
	FMyBondageLifeRoomSettings HostedRoomSettings;

	/** Re-create the hosted room after the server closed it (unreachable / expired). */
	void ReopenHostedRoom();

	/** Tell the server that the P2P connection to this room timed out. */
	void ReportUnreachable(const FString& RoomId);

	/** Realtime callback: the server removed our advertised room. */
	void HandleRoomClosed(const FString& RoomId, const FString& Reason);

	FString GetToken() const;
	FString GetCurrentHostPuid() const;
	int32 GetPlayerCount() const;

	/** Parses one room object; returns false when required fields are missing. */
	static bool ParseRoom(const TSharedPtr<class FJsonObject>& Object, FMyBondageLifeServerRoom& OutRoom);

	/** Extracts the player-facing message from an error payload. */
	static FText MakeErrorText(int32 StatusCode, const FString& Body);

	TArray<FMyBondageLifeServerRoom> CachedRooms;
	FString HostedRoomId;
	FString HostedRoomName;
	FString HostedRoomPuid;
	FString HostedRoomMap;
	int32 HostedRoomMaxPlayers = 8;
	FString JoiningRoomId;
	bool bExplicitEos = false;
	bool bJoiningDedicated = false;

	/** 加入成功后所在的房间（房主关闭/失效时用来退回主菜单）。 */
	FString CurrentRoomId;

	/** 加入房间时房主账号（家具状态查询用）。 */
	FString JoinedHostAccount;

	/** 当前所在房间的房主账号（托管=自己；加入=房间房主）。空表示尚未确定。 */
	FString CurrentRoomHostAccount;

public:
	const FString& GetJoinedHostAccount() const { return JoinedHostAccount; }

	const FString& GetCurrentRoomHostAccount() const { return CurrentRoomHostAccount; }

	void SetCurrentRoomHostAccount(const FString& InHost) { CurrentRoomHostAccount = InHost; }
protected:

	FTimerHandle HeartbeatTimer;
	bool bRequestInFlight = false;
	bool bShuttingDown = false;
	int32 JoinGeneration = 0;

	/** Persistent Slate overlay: survives ClientTravel, unlike the menu widget. */
	void ShowConnectingOverlay(const FText& Text);
	void SetConnectingText(const FText& Text);
	void HideConnectingOverlay();
	bool TickConnectingOverlay(float DeltaSeconds);

	TSharedPtr<class SWidget> ConnectingOverlay;
	TSharedPtr<class STextBlock> ConnectingTextBlock;
	FTSTicker::FDelegateHandle ConnectingTickerHandle;

	bool bOverlayVisible = false;
	bool bTravelStarted = false;
	double ConnectStartedSeconds = 0.0;

	int32 LastCountdownSeconds = -1;
	double TravelStartedSeconds = 0.0;
	FString MenuMapName;
};
