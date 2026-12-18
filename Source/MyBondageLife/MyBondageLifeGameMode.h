// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MyBondageLifeGameMode.generated.h"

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

private:
	bool IsManagedDedicatedRoom() const;

	struct FAdmission
	{
		FString Account;
		FString UniqueId;
		double ExpiresAt = 0;
	};

	void PublishDedicatedStatus();

	FString DeviceCredential;
	FString OfficialApi;
	FString RoomId;
	FString InstanceId;
	FString StatusFile;
	int32 Generation = 0;
	uint32 SupervisorPid = 0;
	TMap<FString, FAdmission> PendingAdmissions;
	FTimerHandle DedicatedStatusTimer;
};



