// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MyBondageLifeRoomBgmActor.generated.h"

class UAudioComponent;
class USceneComponent;

/**
 * 房间 BGM 交互点（父类）。
 * 子蓝图里放模型，房主/管理员靠近后按 R 打开选歌面板。
 * 音乐通过 CurrentBgmId（Replicated）同步到房间内所有客户端，2D 播放。
 */
UCLASS(Blueprintable)
class MYBONDAGELIFE_API AMyBondageLifeRoomBgmActor : public AActor
{
	GENERATED_BODY()

public:
	AMyBondageLifeRoomBgmActor();

	/** 当前播放的 BGM（DT_BGMList.ID）。 */
	UFUNCTION(BlueprintPure, Category = "BGM")
	int32 GetCurrentBgmId() const { return CurrentBgmId; }

	UFUNCTION(BlueprintPure, Category = "BGM")
	FString GetCurrentBgmName() const;

	/** 交互判定点（默认 Actor 位置）。 */
	UFUNCTION(BlueprintPure, Category = "BGM")
	FVector GetInteractionLocation() const;

	UFUNCTION(BlueprintPure, Category = "BGM")
	float GetInteractionRange() const { return InteractionRange; }

	/** 房主/管理员调用：切换到指定音乐（服务器权威）。 */
	UFUNCTION(BlueprintCallable, Category = "BGM")
	void RequestSetBgm(int32 NewBgmId);

	UFUNCTION(Server, Reliable)
	void ServerSetBgm(int32 NewBgmId);

	/** 服务器广播给所有客户端切换。 */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastSetBgm(int32 NewBgmId);

	/** 新客户端进入后获取当前音乐。 */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastSyncBgm(int32 NewBgmId);

	UFUNCTION()
	void OnRep_CurrentBgmId();
	UFUNCTION()
	void HandleBgmFinished();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void ApplyBgmLocally(int32 BgmId);

public:
	/** 交互距离（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BGM")
	float InteractionRange = 250.0f;

	/** 可选：子蓝图放置的交互点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BGM")
	TObjectPtr<USceneComponent> InteractionPointOverride;

	UPROPERTY(ReplicatedUsing = OnRep_CurrentBgmId)
	int32 CurrentBgmId = 1;

private:
	UPROPERTY()
	TObjectPtr<UAudioComponent> BgmAudio;
};
