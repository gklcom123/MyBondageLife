// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyBondageLifeGameMode.h"

#include "Core/MyBondageLifeBgmCatalog.h"
#include "Core/MyBondageLifeDoor.h"
#include "Core/MyBondageLifeRoomBgmActor.h"
#include "Dom/JsonObject.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "MyBondageLifeCharacter.h"
#include "MyBondageLife.h"
#include "Serialization/JsonSerializer.h"

void AMyBondageLifeGameMode::RefreshDedicatedBgmConfig()
{
	if (bDedicatedBgmInitialized || bDedicatedBgmRequestPending)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (Now < NextDedicatedBgmRequest)
	{
		return;
	}

	FString Url = OfficialApi + TEXT("/dedicated/config?generation=") + FString::FromInt(Generation);
	if (!RoomId.IsEmpty())
	{
		Url += TEXT("&roomId=") + FGenericPlatformHttp::UrlEncode(RoomId);
	}

	const auto Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Url);
	Request->SetHeader(TEXT("ngrok-skip-browser-warning"), TEXT("1"));
	Request->SetVerb(TEXT("GET"));
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + DeviceCredential);
	Request->SetTimeout(4.0f);
	Request->OnProcessRequestComplete().BindWeakLambda(this,
		[this](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			bDedicatedBgmRequestPending = false;
			TSharedPtr<FJsonObject> Result;
			const int32 Status = Response ? Response->GetResponseCode() : 0;
			double BgmValue = 0.0;
			const bool bParsed = bConnected && Status == 200 && Response
				&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Result)
				&& Result && Result->TryGetNumberField(TEXT("bgmId"), BgmValue);
			if (!bParsed)
			{
				NextDedicatedBgmRequest = FPlatformTime::Seconds() + (Status == 429 ? 4.0 : 1.0);
				return;
			}

			const int32 BgmId = FMyBondageLifeBgmCatalog::ClampId(
				FMath::RoundToInt(static_cast<float>(BgmValue)));
			TArray<AMyBondageLifeRoomBgmActor*> Actors;
			bool bAlreadySetByClient = false;
			for (TActorIterator<AMyBondageLifeRoomBgmActor> It(GetWorld()); It; ++It)
			{
				AMyBondageLifeRoomBgmActor* Actor = *It;
				if (!Actor)
				{
					continue;
				}
				Actors.Add(Actor);
				if (Actor->GetCurrentBgmId() != 1)
				{
					bAlreadySetByClient = true;
				}
			}

			if (Actors.Num() > 0)
			{
				if (!bAlreadySetByClient)
				{
					for (AMyBondageLifeRoomBgmActor* Actor : Actors)
					{
						Actor->CurrentBgmId = BgmId;
						Actor->MulticastSetBgm(BgmId);
					}
					UE_LOG(LogMyBondageLife, Log, TEXT("Dedicated BGM: applied saved room BGM %d."), BgmId);
				}
				bDedicatedBgmInitialized = true;
				return;
			}

			// No room BGM actor is present yet; retry after the map has finished loading.
			NextDedicatedBgmRequest = FPlatformTime::Seconds() + 1.0;
		});
	bDedicatedBgmRequestPending = Request->ProcessRequest();
	if (!bDedicatedBgmRequestPending)
	{
		NextDedicatedBgmRequest = FPlatformTime::Seconds() + 1.0;
	}
}

void AMyBondageLifeGameMode::RefreshDedicatedRoomState()
{
	RefreshDedicatedBgmConfig();

	const double Now = FPlatformTime::Seconds();
	if (bRoomStateRequestPending || Now < NextRoomStateRequest) { return; }

	const bool bFull = !bRoomStateReady || Now - LastFullRoomState >= 25.0;
	FString Url = OfficialApi + TEXT("/dedicated/room-state?mapName=") + FGenericPlatformHttp::UrlEncode(MapName);
	if (!bFull)
	{
		// Include the last millisecond so writes sharing a timestamp can still be seen.
		const FDateTime Since = RoomStateVersion - FTimespan::FromMilliseconds(1);
		Url += TEXT("&since=") + FGenericPlatformHttp::UrlEncode(Since.ToIso8601());
	}

	const auto Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Url);
	Request->SetHeader(TEXT("ngrok-skip-browser-warning"), TEXT("1"));
	Request->SetVerb(TEXT("GET"));
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + DeviceCredential);
	Request->SetTimeout(4.0f);
	Request->OnProcessRequestComplete().BindWeakLambda(this,
		[this, bFull](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			bRoomStateRequestPending = false;
			TSharedPtr<FJsonObject> Result;
			const int32 Status = Response ? Response->GetResponseCode() : 0;
			const bool bApplied = bConnected && Status == 200
				&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Result)
				&& Result && ApplyDedicatedRoomState(*Result, bFull);
			const double Now = FPlatformTime::Seconds();
			if (bApplied)
			{
				bRoomStateReady = true;
				if (bFull) { LastFullRoomState = Now; }
				NextRoomStateRequest = Now + (GetNumPlayers() > 0 ? 1.0 : 4.0);
			}
			else
			{
				bRoomStateReady = false;
				NextRoomStateRequest = Now + (Status == 429 ? 4.0 : 1.0);
			}
		});
	bRoomStateRequestPending = Request->ProcessRequest();
	if (!bRoomStateRequestPending) { NextRoomStateRequest = Now + 1.0; }
}

bool AMyBondageLifeGameMode::ApplyDedicatedRoomState(const FJsonObject& Snapshot, bool bFull)
{
	FString ReceivedRoom, ReceivedInstance, ReceivedMap, Version;
	int32 ReceivedGeneration = 0;
	bool bReceivedFull = false;
	FDateTime NextVersion;
	const TArray<TSharedPtr<FJsonValue>>* Doors = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Furniture = nullptr;
	if (!Snapshot.TryGetStringField(TEXT("roomId"), ReceivedRoom) || ReceivedRoom != RoomId
		|| !Snapshot.TryGetStringField(TEXT("instanceId"), ReceivedInstance) || ReceivedInstance != InstanceId
		|| !Snapshot.TryGetNumberField(TEXT("generation"), ReceivedGeneration) || ReceivedGeneration != Generation
		|| !Snapshot.TryGetStringField(TEXT("mapName"), ReceivedMap) || ReceivedMap != MapName
		|| !Snapshot.TryGetStringField(TEXT("stateVersion"), Version) || !FDateTime::ParseIso8601(*Version, NextVersion)
		|| !Snapshot.TryGetBoolField(TEXT("full"), bReceivedFull) || bReceivedFull != bFull
		|| !Snapshot.TryGetArrayField(TEXT("doors"), Doors) || !Snapshot.TryGetArrayField(TEXT("furniture"), Furniture))
	{
		return false;
	}

	TMap<FString, TPair<bool, bool>> DoorStates;
	for (const auto& Value : *Doors)
	{
		const auto Row = Value->AsObject();
		FString Name;
		bool bOpen, bLocked;
		if (Row && Row->TryGetStringField(TEXT("doorName"), Name)
			&& Row->TryGetBoolField(TEXT("open"), bOpen) && Row->TryGetBoolField(TEXT("locked"), bLocked))
		{
			DoorStates.Emplace(MoveTemp(Name), TPair<bool, bool>(bOpen, bLocked));
		}
	}
	for (TActorIterator<AMyBondageLifeDoor> Door(GetWorld()); Door; ++Door)
	{
		const FString Name = Door->GetDoorName();
		if (Name.IsEmpty()) { continue; }
		const auto* State = DoorStates.Find(Name);
		if (State || bFull)
		{
			if (Door->IsOpen() != (State && State->Key)) { Door->ApplyOpenState(State && State->Key); }
			if (Door->IsLocked() != (State && State->Value)) { Door->ApplyLockedState(State && State->Value); }
		}
	}

	if (bFull) { DedicatedFurnitureOccupants.Reset(); }
	for (const auto& Value : *Furniture)
	{
		const auto Row = Value->AsObject();
		FString FurnitureId, Occupant;
		if (!Row || !Row->TryGetStringField(TEXT("furnitureId"), FurnitureId)) { continue; }
		if (Row->TryGetStringField(TEXT("occupant"), Occupant) && !Occupant.IsEmpty())
		{
			DedicatedFurnitureOccupants.Add(MoveTemp(FurnitureId), Occupant.ToLower());
		}
		else
		{
			DedicatedFurnitureOccupants.Remove(FurnitureId);
		}
	}
	TMap<FString, FString> FurnitureByAccount;
	for (const auto& Entry : DedicatedFurnitureOccupants)
	{
		FurnitureByAccount.Add(Entry.Value, Entry.Key);
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		const APlayerState* State = Controller ? Controller->GetPlayerState<APlayerState>() : nullptr;
		if (auto* Pawn = Controller ? Cast<AMyBondageLifeCharacter>(Controller->GetPawn()) : nullptr; Pawn && State)
		{
			Pawn->ApplyDedicatedFurnitureState(FurnitureByAccount.FindRef(State->GetPlayerName().ToLower()));
		}
	}
	RoomStateVersion = NextVersion;
	return true;
}
