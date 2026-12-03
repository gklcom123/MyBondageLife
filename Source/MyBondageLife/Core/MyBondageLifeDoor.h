// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MyBondageLifeDoor.generated.h"

class USceneComponent;
class UStaticMeshComponent;

/**
 * 可交互的门。
 *
 * 蓝图（Actor_Door）继承本类，需要：
 *  - 门轴：场景组件命名为 DoorPivot（或加 Tag "DoorPivot"）
 *  - 门体网格：组件 Tag 设为 "door"
 *  - DoorName：每扇门唯一的可编辑字符串，用于服务端存储
 */
UCLASS()
class MYBONDAGELIFE_API AMyBondageLifeDoor : public AActor
{
	GENERATED_BODY()

public:
	AMyBondageLifeDoor();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 每扇门唯一的键（服务端按房主 + DoorName 存储）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door")
	FString DoorName;

	/** 玩家多近才能与这扇门交互（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door", meta = (ClampMin = "50.0", ClampMax = "2000.0"))
	float InteractRange = 300.0f;

	/** 开关门旋转过渡时长（秒）。设为 0 则瞬时开关。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float OpenCloseDuration = 0.35f;

	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsOpen() const { return bOpen; }

	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsLocked() const { return bLocked; }

	UFUNCTION(BlueprintPure, Category = "Door")
	FString GetDoorName() const { return DoorName; }

	/** 服务端调用：设置开关状态并同步到所有客户端。 */
	void ApplyOpenState(bool bNewOpen);

	/** 服务端调用：设置上锁状态并同步到所有客户端。 */
	void ApplyLockedState(bool bNewLocked);

	/** 客户端按服务端拉取到的状态本地应用（不改复制属性，等服务器确认）。 */
	void ApplyStateLocal(bool bNewOpen, bool bNewLocked);

protected:
	UFUNCTION()
	void OnRep_Open();

	UFUNCTION()
	void OnRep_Locked();

	/** 缓存门轴初始旋转、所有 Tag=door 的网格及其原始碰撞配置。 */
	void CacheDoorParts();

	/** 立即把门轴摆到当前 OpenAlpha 对应的角度。 */
	void UpdatePivotTransform();

	/** bBlock=true 恢复门体原始碰撞，false 全部 NoCollision。 */
	void ApplyDoorCollision(bool bBlock);

	UPROPERTY(ReplicatedUsing = OnRep_Open)
	bool bOpen = false;

	UPROPERTY(ReplicatedUsing = OnRep_Locked)
	bool bLocked = false;

	/** 门轴关着时的相对旋转。 */
	FRotator ClosedPivotRotation = FRotator::ZeroRotator;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> DoorMeshes;

	/** 每个门体网格原始碰撞配置，用于关门时还原。 */
	TArray<FName> DoorMeshProfiles;

	/** 运行时找到的门轴组件（蓝图里名为 DoorPivot 的场景组件）。 */
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> CachedPivot;

	bool bPartsCached = false;

	/** 0 = 全关，1 = 全开。用于旋转过渡。 */
	float OpenAlpha = 0.0f;
	float TargetOpenAlpha = 0.0f;
	bool bPivotReady = false;
	/** 关门动画结束后再恢复碰撞。 */
	bool bPendingBlockCollision = false;
};
