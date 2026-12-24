// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MyBondageLifeGameMode.generated.h"

class FJsonObject;

/**
 *  Simple GameMode for a third person game
 */
UCLASS(abstract)
class AMyBondageLifeGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	
	/** Constructor */
	AMyBondageLifeGameMode();

	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual void ChangeName(AController* Controller, const FString& Name, bool bNameChange) override;
	virtual void PreLoginAsync(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
		const FOnPreLoginCompleteDelegate& OnComplete) override;
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId,
		const FString& Options, const FString& Portal = TEXT("")) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

	bool IsManagedDedicatedRoom() const;

private:
	struct FAdmission
	{
		FString Account;
		FString CharacterName;
		FString UniqueId;
		double ExpiresAt = 0;
	};

	void PublishDedicatedStatus();
	void BroadcastDedicatedPresence(const FString& Message, const AController* Excluded = nullptr) const;
	void RefreshDedicatedRoomState();
	void RefreshDedicatedBgmConfig();
	bool ApplyDedicatedRoomState(const FJsonObject& Snapshot, bool bFull);
	void PreLoginWhenRoomStateReady(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
		const FOnPreLoginCompleteDelegate& OnComplete, double Deadline);

	FString DeviceCredential;
	FString OfficialApi;
	FString RoomId;
	FString InstanceId;
	FString StatusFile;
	FString MapName;
	FDateTime RoomStateVersion;
	double LastFullRoomState = 0.0;
	double NextRoomStateRequest = 0.0;
	double NextDedicatedBgmRequest = 0.0;
	bool bRoomStateReady = false;
	bool bRoomStateRequestPending = false;
	bool bDedicatedBgmInitialized = false;
	bool bDedicatedBgmRequestPending = false;
	TMap<FString, FString> DedicatedFurnitureOccupants;
	int32 Generation = 0;
	uint32 SupervisorPid = 0;
	TMap<FString, FAdmission> PendingAdmissions;
	TMap<TWeakObjectPtr<AController>, FString> DedicatedPresenceNames;
	FTimerHandle DedicatedStatusTimer;
	FTimerHandle DedicatedRoomStateTimer;
};


