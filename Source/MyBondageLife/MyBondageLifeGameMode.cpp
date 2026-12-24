// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyBondageLifeGameMode.h"
#include "MyBondageLifeCharacter.h"
#include "MyBondageLifePlayerController.h"

#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/NetworkVersion.h"
#include "Misc/Parse.h"
#include "MyBondageLife.h"
#include "Network/MyBondageLifeSessionSubsystem.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"

namespace
{
	bool IsLocalAddress(const FString& Address)
	{
		return Address == TEXT("127.0.0.1") || Address.StartsWith(TEXT("127.0.0.1:"))
			|| Address == TEXT("::1") || Address.StartsWith(TEXT("[::1]:"));
	}

	bool IsAdmissionValue(const FString& Value)
	{
		if (Value.Len() < 8 || Value.Len() > 256)
		{
			return false;
		}
		for (const TCHAR Character : Value)
		{
			if (!FChar::IsAlnum(Character) && Character != TEXT('-') && Character != TEXT('_'))
			{
				return false;
			}
		}
		return true;
	}
}

AMyBondageLifeGameMode::AMyBondageLifeGameMode()
{
}

void AMyBondageLifeGameMode::StartPlay()
{
	Super::StartPlay();
	if (!IsManagedDedicatedRoom())
	{
		return;
	}

	DeviceCredential = FPlatformMisc::GetEnvironmentVariable(TEXT("MBL_DEVICE_CREDENTIAL"));
	OfficialApi = FPlatformMisc::GetEnvironmentVariable(TEXT("MBL_OFFICIAL_API"));
	FParse::Value(FCommandLine::Get(), TEXT("MBLRoomId="), RoomId);
	FParse::Value(FCommandLine::Get(), TEXT("MBLInstanceId="), InstanceId);
	FParse::Value(FCommandLine::Get(), TEXT("MBLGeneration="), Generation);
	FParse::Value(FCommandLine::Get(), TEXT("MBLSupervisorPid="), SupervisorPid);
	FParse::Value(FCommandLine::Get(), TEXT("MBLStatusFile="), StatusFile);
	MapName = GetWorld()->GetMapName();
	const bool bValidApi = OfficialApi.StartsWith(TEXT("https://"))
		|| OfficialApi.StartsWith(TEXT("http://127.0.0.1:"));
	if (!bValidApi || DeviceCredential.IsEmpty() || RoomId.IsEmpty() || InstanceId.IsEmpty()
		|| StatusFile.IsEmpty() || Generation <= 0 || !SupervisorPid)
	{
		StatusFile.Reset();
		FPlatformMisc::RequestExit(false);
		return;
	}

	PublishDedicatedStatus();
	GetWorldTimerManager().SetTimer(DedicatedStatusTimer, this, &ThisClass::PublishDedicatedStatus, 1.0f, true);
	GetWorldTimerManager().SetTimer(DedicatedRoomStateTimer, this, &ThisClass::RefreshDedicatedRoomState, 1.0f, true);
	RefreshDedicatedBgmConfig();
}

void AMyBondageLifeGameMode::PublishDedicatedStatus()
{
	if (!FPlatformProcess::IsApplicationRunning(SupervisorPid))
	{
		FPlatformMisc::RequestExit(false);
		return;
	}

	const double Now = FPlatformTime::Seconds();
	for (auto It = PendingAdmissions.CreateIterator(); It; ++It)
	{
		if (It.Value().ExpiresAt <= Now)
		{
			It.RemoveCurrent();
		}
	}

	if (!GetWorld()->GetNetDriver())
	{
		return;
	}

	const auto Status = MakeShared<FJsonObject>();
	Status->SetNumberField(TEXT("generation"), Generation);
	Status->SetNumberField(TEXT("playerCount"), GetNumPlayers());
	Status->SetStringField(TEXT("networkCompatibility"), FString::Printf(TEXT("%u"), FNetworkVersion::GetLocalNetworkVersion()));
	Status->SetStringField(TEXT("buildVersion"), FNetworkVersion::GetProjectVersion());
	FString Payload;
	FJsonSerializer::Serialize(Status, TJsonWriterFactory<>::Create(&Payload));
	const FString Temporary = StatusFile + TEXT(".tmp");
	if (FFileHelper::SaveStringToFile(Payload, *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		IFileManager::Get().Move(*StatusFile, *Temporary, true, true, false, true);
	}
}

void AMyBondageLifeGameMode::RestartPlayer(AController* NewPlayer)
{
	// Login and the main menu need no player body. Avoid spawning the pawn until
	// the room/session has actually started, so menu characters never run their
	// equipment effects, animations, or audio.
	if (GetNetMode() != NM_DedicatedServer)
	{
		const UMyBondageLifeSessionSubsystem* Session = GetWorld() && GetWorld()->GetGameInstance()
			? GetWorld()->GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>()
			: nullptr;
		if (!Session || !Session->IsInSession())
		{
			UE_LOG(LogMyBondageLife, Log,
				TEXT("GameMode: skipping the player pawn before entering a session."));
			return;
		}
	}

	Super::RestartPlayer(NewPlayer);
	if (IsManagedDedicatedRoom() && NewPlayer)
	{
		const APlayerState* State = NewPlayer->GetPlayerState<APlayerState>();
		if (AMyBondageLifeCharacter* Character = Cast<AMyBondageLifeCharacter>(NewPlayer->GetPawn()); Character && State)
		{
			Character->SetAccountNameFree(State->GetPlayerName());
		}
	}
}

bool AMyBondageLifeGameMode::IsManagedDedicatedRoom() const
{
	return GetNetMode() == NM_DedicatedServer && FParse::Param(FCommandLine::Get(), TEXT("MBLManaged"));
}

void AMyBondageLifeGameMode::ChangeName(AController* Controller, const FString& Name, bool bNameChange)
{
	if (!IsManagedDedicatedRoom())
	{
		Super::ChangeName(Controller, Name, bNameChange);
	}
}

void AMyBondageLifeGameMode::PreLoginAsync(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
	const FOnPreLoginCompleteDelegate& OnComplete)
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		Super::PreLoginAsync(Options, Address, UniqueId, OnComplete);
		return;
	}
	if (!IsManagedDedicatedRoom())
	{
		if (IsLocalAddress(Address))
		{
			Super::PreLoginAsync(Options, Address, UniqueId, OnComplete);
			return;
		}
		OnComplete.ExecuteIfBound(TEXT("DEDICATED_ADMISSION_REQUIRED"));
		return;
	}

	const FString Ticket = UGameplayStatics::ParseOption(Options, TEXT("MBLTicket"));
	const FString Challenge = UGameplayStatics::ParseOption(Options, TEXT("MBLChallenge"));
	if (StatusFile.IsEmpty() || !IsAdmissionValue(Ticket) || !IsAdmissionValue(Challenge))
	{
		OnComplete.ExecuteIfBound(TEXT("DEDICATED_ADMISSION_REQUIRED"));
		return;
	}

	PreLoginWhenRoomStateReady(Options, Address, UniqueId, OnComplete, FPlatformTime::Seconds() + 5.0);
}

void AMyBondageLifeGameMode::PreLoginWhenRoomStateReady(const FString& Options, const FString& Address,
	const FUniqueNetIdRepl& UniqueId, const FOnPreLoginCompleteDelegate& OnComplete, double Deadline)
{
	if (!bRoomStateReady)
	{
		if (FPlatformTime::Seconds() >= Deadline)
		{
			OnComplete.ExecuteIfBound(TEXT("DEDICATED_ROOM_STATE_UNAVAILABLE"));
			return;
		}
		FTimerHandle Retry;
		GetWorldTimerManager().SetTimer(Retry, FTimerDelegate::CreateWeakLambda(this,
			[this, Options, Address, UniqueId, OnComplete, Deadline]()
			{
				PreLoginWhenRoomStateReady(Options, Address, UniqueId, OnComplete, Deadline);
			}), 0.25f, false);
		return;
	}

	FString EngineError;
	PreLogin(Options, Address, UniqueId, EngineError);
	if (!EngineError.IsEmpty())
	{
		OnComplete.ExecuteIfBound(EngineError);
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	const FString Ticket = UGameplayStatics::ParseOption(Options, TEXT("MBLTicket"));
	Body->SetStringField(TEXT("ticket"), Ticket);
	Body->SetStringField(TEXT("challenge"), UGameplayStatics::ParseOption(Options, TEXT("MBLChallenge")));
	Body->SetStringField(TEXT("instanceId"), InstanceId);
	Body->SetNumberField(TEXT("generation"), Generation);
	if (FParse::Param(FCommandLine::Get(), TEXT("MBLRequireEncryption")))
	{
		const FString TransportKeyId = UGameplayStatics::ParseOption(Options, TEXT("EncryptionToken"));
		if (!IsAdmissionValue(TransportKeyId))
		{
			OnComplete.ExecuteIfBound(TEXT("DEDICATED_ADMISSION_REQUIRED"));
			return;
		}
		Body->SetStringField(TEXT("transportKeyId"), TransportKeyId);
	}
	FString Json;
	FJsonSerializer::Serialize(Body, TJsonWriterFactory<>::Create(&Json));

	const FHttpRequestRef Request = FHttpModule::Get().CreateRequest();
	Request->SetHeader(TEXT("ngrok-skip-browser-warning"), TEXT("1"));
	Request->SetURL(OfficialApi + TEXT("/dedicated/admissions/consume"));
	Request->SetHeader(TEXT("ngrok-skip-browser-warning"), TEXT("1"));
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + DeviceCredential);
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetContentAsString(Json);
	Request->SetTimeout(8.0f);
	const TWeakObjectPtr<AMyBondageLifeGameMode> WeakThis(this);
	Request->OnProcessRequestComplete().BindLambda(
		[WeakThis, Ticket, NetId = UniqueId.ToString(), OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			AMyBondageLifeGameMode* Mode = WeakThis.Get();
			TSharedPtr<FJsonObject> Result;
			FString Account;
			FString VerifiedRoom;
			FString VerifiedInstance;
			int32 VerifiedGeneration = 0;
			bool bAccepted = false;
			if (!Mode || !bConnected || !Response || Response->GetResponseCode() != 200
				|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Result)
				|| !Result || !Result->TryGetBoolField(TEXT("ok"), bAccepted) || !bAccepted
				|| !Result->TryGetStringField(TEXT("account"), Account) || Account.IsEmpty()
				|| !Result->TryGetStringField(TEXT("roomId"), VerifiedRoom) || VerifiedRoom != Mode->RoomId
				|| !Result->TryGetStringField(TEXT("instanceId"), VerifiedInstance) || VerifiedInstance != Mode->InstanceId
				|| !Result->TryGetNumberField(TEXT("generation"), VerifiedGeneration) || VerifiedGeneration != Mode->Generation)
			{
				OnComplete.ExecuteIfBound(TEXT("DEDICATED_ADMISSION_FAILED"));
				return;
			}

			FString CharacterName;
			Result->TryGetStringField(TEXT("characterName"), CharacterName);
			Mode->PendingAdmissions.Add(Ticket, { MoveTemp(Account), MoveTemp(CharacterName), NetId, FPlatformTime::Seconds() + 20.0 });
			OnComplete.ExecuteIfBound(FString());
		});
	if (!Request->ProcessRequest())
	{
		Request->OnProcessRequestComplete().Unbind();
		OnComplete.ExecuteIfBound(TEXT("DEDICATED_ADMISSION_FAILED"));
	}
}

FString AMyBondageLifeGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId,
	const FString& Options, const FString& Portal)
{
	FAdmission Admission;
	const bool bManaged = IsManagedDedicatedRoom();
	if (bManaged)
	{
		const FString Ticket = UGameplayStatics::ParseOption(Options, TEXT("MBLTicket"));
		if (!PendingAdmissions.RemoveAndCopyValue(Ticket, Admission)
			|| Admission.UniqueId != UniqueId.ToString() || Admission.ExpiresAt <= FPlatformTime::Seconds())
		{
			return TEXT("DEDICATED_ADMISSION_FAILED");
		}
	}

	const FString Error = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
	if (bManaged && Error.IsEmpty() && NewPlayerController->PlayerState)
	{
		Super::ChangeName(NewPlayerController, Admission.Account, false);
		DedicatedPresenceNames.Add(NewPlayerController,
			Admission.CharacterName.IsEmpty() ? Admission.Account : Admission.CharacterName);
	}
	return Error;
}

void AMyBondageLifeGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (const FString* Name = DedicatedPresenceNames.Find(NewPlayer))
	{
		BroadcastDedicatedPresence(FString::Printf(TEXT("%s进入了房间"), **Name));
	}
}

void AMyBondageLifeGameMode::Logout(AController* Exiting)
{
	FString Name;
	if (DedicatedPresenceNames.RemoveAndCopyValue(Exiting, Name))
	{
		BroadcastDedicatedPresence(FString::Printf(TEXT("%s离开了房间"), *Name), Exiting);
	}
	Super::Logout(Exiting);
}

void AMyBondageLifeGameMode::BroadcastDedicatedPresence(const FString& Message, const AController* Excluded) const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AMyBondageLifePlayerController* Controller = Cast<AMyBondageLifePlayerController>(It->Get()))
		{
			if (Controller != Excluded)
			{
				Controller->ClientReceiveSystemMessage(Message);
			}
		}
	}
}
