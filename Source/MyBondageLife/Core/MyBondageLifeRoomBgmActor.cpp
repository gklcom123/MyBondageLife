// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeRoomBgmActor.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Core/MyBondageLifeBgmCatalog.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundCue.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Engine/GameInstance.h"

AMyBondageLifeRoomBgmActor::AMyBondageLifeRoomBgmActor()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	BgmAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("BgmAudio"));
	BgmAudio->SetupAttachment(Root);
	BgmAudio->bAutoActivate = false;
	BgmAudio->bAllowSpatialization = false;
	BgmAudio->bIsUISound = true;
	BgmAudio->SetVolumeMultiplier(1.0f);
}

void AMyBondageLifeRoomBgmActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMyBondageLifeRoomBgmActor, CurrentBgmId);
}

FString AMyBondageLifeRoomBgmActor::GetCurrentBgmName() const
{
	return FMyBondageLifeBgmCatalog::GetDisplayName(CurrentBgmId);
}

FVector AMyBondageLifeRoomBgmActor::GetInteractionLocation() const
{
	return (InteractionPointOverride ? InteractionPointOverride->GetComponentLocation() : GetActorLocation());
}

void AMyBondageLifeRoomBgmActor::BeginPlay()
{
	Super::BeginPlay();
	// 客户端初始同步：服务器把当前曲目广播一次。
	if (HasAuthority())
	{
		MulticastSyncBgm(CurrentBgmId);
	}
	else
	{
		ApplyBgmLocally(CurrentBgmId);
	}
}

void AMyBondageLifeRoomBgmActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (BgmAudio)
	{
		BgmAudio->Stop();
	}
	Super::EndPlay(EndPlayReason);
}

void AMyBondageLifeRoomBgmActor::RequestSetBgm(int32 NewBgmId)
{
	if (HasAuthority())
	{
		ServerSetBgm(NewBgmId);
	}
	else
	{
		ServerSetBgm(NewBgmId);
	}
}

void AMyBondageLifeRoomBgmActor::ServerSetBgm_Implementation(int32 NewBgmId)
{
	const int32 Clamped = FMyBondageLifeBgmCatalog::ClampId(NewBgmId);
	CurrentBgmId = Clamped;
	MulticastSetBgm(Clamped);
}

void AMyBondageLifeRoomBgmActor::MulticastSetBgm_Implementation(int32 NewBgmId)
{
	ApplyBgmLocally(NewBgmId);
}

void AMyBondageLifeRoomBgmActor::MulticastSyncBgm_Implementation(int32 NewBgmId)
{
	ApplyBgmLocally(NewBgmId);
}

void AMyBondageLifeRoomBgmActor::OnRep_CurrentBgmId()
{
	ApplyBgmLocally(CurrentBgmId);
}

void AMyBondageLifeRoomBgmActor::ApplyBgmLocally(int32 BgmId)
{
	if (!BgmAudio)
	{
		return;
	}

	USoundCue* Cue = FMyBondageLifeBgmCatalog::LoadCue(BgmId);
	if (!Cue)
	{
		BgmAudio->Stop();
		return;
	}

	if (BgmAudio->Sound == Cue && BgmAudio->IsPlaying())
	{
		return;
	}

	BgmAudio->Stop();
	BgmAudio->SetSound(Cue);
	BgmAudio->Play();
}
void AMyBondageLifeRoomBgmActor::HandleBgmFinished()
{
	// SoundCue 没有 Loop 节点时，用重新播放实现循环。
	ApplyBgmLocally(CurrentBgmId);
}