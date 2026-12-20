// Copyright Epic Games, Inc. All Rights Reserved.

#include "Network/MyBondageLifeGameInstance.h"

#include "Dom/JsonObject.h"
#include "Engine/NetworkDelegates.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/Base64.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	constexpr int32 KeySize = 32;
	const TCHAR* ComponentSection = TEXT("PacketHandlerComponents");
	const TCHAR* ComponentSetting = TEXT("EncryptionComponent");

	bool IsKeyId(const FString& Id)
	{
		if (Id.Len() < 16 || Id.Len() > 128) { return false; }
		for (const TCHAR C : Id)
		{
			if (!((C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z')
				|| (C >= '0' && C <= '9') || C == '-' || C == '_'))
			{
				return false;
			}
		}
		return true;
	}
}

void UMyBondageLifeGameInstance::Init()
{
	Super::Init();
	bRequireServerEncryption = IsRunningDedicatedServer() && FParse::Param(FCommandLine::Get(), TEXT("MBLRequireEncryption"));
	if (bRequireServerEncryption)
	{
		EnableDedicatedEncryption();
		if (IConsoleVariable* AllowEncryption = IConsoleManager::Get().FindConsoleVariable(TEXT("net.AllowEncryption")))
		{
			AllowEncryption->Set(2, ECVF_SetByCode);
		}
	}
}

void UMyBondageLifeGameInstance::Shutdown()
{
	ClearDedicatedEncryption();
	Super::Shutdown();
}

void UMyBondageLifeGameInstance::EnableDedicatedEncryption()
{
	if (!bDedicatedEncryption)
	{
		GConfig->GetString(ComponentSection, ComponentSetting, PreviousEncryptionComponent, GEngineIni);
		GConfig->SetString(ComponentSection, ComponentSetting, TEXT("AESGCMHandlerComponent"), GEngineIni);
		bDedicatedEncryption = true;
	}
}

bool UMyBondageLifeGameInstance::PrepareDedicatedEncryption(const FString& EncodedKey)
{
	TArray<uint8> Key;
	if (!FBase64::Decode(EncodedKey, Key) || Key.Num() != KeySize)
	{
		return false;
	}
	ClearDedicatedEncryption();
	PendingKey = MoveTemp(Key);
	EnableDedicatedEncryption();
	return true;
}

void UMyBondageLifeGameInstance::ClearDedicatedEncryption()
{
	if (!PendingKey.IsEmpty())
	{
		FMemory::Memzero(PendingKey.GetData(), PendingKey.Num());
		PendingKey.Reset();
	}
	if (bDedicatedEncryption)
	{
		GConfig->SetString(ComponentSection, ComponentSetting, *PreviousEncryptionComponent, GEngineIni);
		bDedicatedEncryption = false;
	}
}

void UMyBondageLifeGameInstance::ReceivedNetworkEncryptionAck(const FOnEncryptionKeyResponse& Delegate)
{
	if (!bDedicatedEncryption || PendingKey.Num() != KeySize)
	{
		Super::ReceivedNetworkEncryptionAck(Delegate);
		return;
	}
	FEncryptionKeyResponse Response;
	Response.Response = EEncryptionResponse::Success;
	Response.EncryptionData.Key = MoveTemp(PendingKey);
	Delegate.ExecuteIfBound(Response);
}

EEncryptionFailureAction UMyBondageLifeGameInstance::ReceivedNetworkEncryptionFailure(UNetConnection* Connection)
{
	return bDedicatedEncryption ? EEncryptionFailureAction::RejectConnection
		: Super::ReceivedNetworkEncryptionFailure(Connection);
}

void UMyBondageLifeGameInstance::ReceivedNetworkEncryptionToken(const FString& EncryptionToken,
	const FOnEncryptionKeyResponse& Delegate)
{
	if (!bRequireServerEncryption || !IsKeyId(EncryptionToken))
	{
		Super::ReceivedNetworkEncryptionToken(EncryptionToken, Delegate);
		return;
	}

	const FString Credential = FPlatformMisc::GetEnvironmentVariable(TEXT("MBL_DEVICE_CREDENTIAL"));
	const FString Api = FPlatformMisc::GetEnvironmentVariable(TEXT("MBL_OFFICIAL_API"));
	FString InstanceId;
	int32 Generation = 0;
	FParse::Value(FCommandLine::Get(), TEXT("MBLInstanceId="), InstanceId);
	FParse::Value(FCommandLine::Get(), TEXT("MBLGeneration="), Generation);
	const bool bLocalTest = Api.StartsWith(TEXT("http://127.0.0.1:"))
		&& FParse::Param(FCommandLine::Get(), TEXT("MBLLocalTransportTest"));
	if (Credential.IsEmpty() || InstanceId.IsEmpty() || Generation <= 0 || (!Api.StartsWith(TEXT("https://")) && !bLocalTest))
	{
		Delegate.ExecuteIfBound(FEncryptionKeyResponse(EEncryptionResponse::Failure, TEXT("Invalid dedicated transport settings")));
		return;
	}

	auto Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("keyId"), EncryptionToken);
	Body->SetStringField(TEXT("instanceId"), InstanceId);
	Body->SetNumberField(TEXT("generation"), Generation);
	FString Payload;
	FJsonSerializer::Serialize(Body, TJsonWriterFactory<>::Create(&Payload));
	RequestDedicatedTransportKey(Api, Credential, Payload, EncryptionToken, Delegate, true);
}

void UMyBondageLifeGameInstance::RequestDedicatedTransportKey(const FString& Api, const FString& Credential,
	const FString& Payload, const FString& KeyId, const FOnEncryptionKeyResponse& Delegate, bool bRetryAllowed)
{
	const FHttpRequestRef Request = FHttpModule::Get().CreateRequest();
	Request->SetHeader(TEXT("ngrok-skip-browser-warning"), TEXT("1"));
	Request->SetURL(Api + TEXT("/dedicated/admissions/transport-key"));
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Credential);
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetContentAsString(Payload);
	Request->SetTimeout(3.0f);
	Request->OnProcessRequestComplete().BindWeakLambda(this,
		[this, Delegate, KeyId, Api, Credential, Payload, bRetryAllowed](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			const int32 StatusCode = Response ? Response->GetResponseCode() : 0;
			if (bRetryAllowed && (!bConnected || StatusCode == 0 || StatusCode == 502 || StatusCode == 503 || StatusCode == 504))
			{
				RequestDedicatedTransportKey(Api, Credential, Payload, KeyId, Delegate, false);
				return;
			}
			TSharedPtr<FJsonObject> Result;
			FString Id;
			FString Key;
			FEncryptionKeyResponse Reply(EEncryptionResponse::Failure, TEXT("Dedicated transport not authorized"));
			if (bConnected && Response && Response->GetResponseCode() == 200
				&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Result)
				&& Result && Result->TryGetStringField(TEXT("keyId"), Id) && Id == KeyId
				&& Result->TryGetStringField(TEXT("key"), Key) && FBase64::Decode(Key, Reply.EncryptionData.Key)
				&& Reply.EncryptionData.Key.Num() == KeySize)
			{
				Reply.Response = EEncryptionResponse::Success;
				Reply.ErrorMsg.Reset();
			}
			Delegate.ExecuteIfBound(Reply);
		});
	if (!Request->ProcessRequest())
	{
		Request->OnProcessRequestComplete().Unbind();
		Delegate.ExecuteIfBound(FEncryptionKeyResponse(EEncryptionResponse::Failure, TEXT("Transport service unavailable")));
	}
}
