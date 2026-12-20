// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Engine/GameInstance.h"
#include "MyBondageLifeGameInstance.generated.h"

UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual void Shutdown() override;
	virtual void ReceivedNetworkEncryptionToken(const FString& EncryptionToken, const FOnEncryptionKeyResponse& Delegate) override;
	virtual void ReceivedNetworkEncryptionAck(const FOnEncryptionKeyResponse& Delegate) override;
	virtual EEncryptionFailureAction ReceivedNetworkEncryptionFailure(UNetConnection* Connection) override;

	bool PrepareDedicatedEncryption(const FString& EncodedKey);
	void ClearDedicatedEncryption();

private:
	void EnableDedicatedEncryption();
	void RequestDedicatedTransportKey(const FString& Api, const FString& Credential, const FString& Payload,
		const FString& KeyId, const FOnEncryptionKeyResponse& Delegate, bool bRetryAllowed);

	TArray<uint8> PendingKey;
	FString PreviousEncryptionComponent;
	bool bDedicatedEncryption = false;
	bool bRequireServerEncryption = false;
};
