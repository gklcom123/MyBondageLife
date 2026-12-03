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
 *  - DoorPivot：门轴场景组件（默认查找同名组件）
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
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 每扇门唯一的键（服务端按房主 + DoorName 存储）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door")
	FString DoorName;

	/** 玩家多近才能与这扇门交互（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door", meta = (ClampMin = "50.0", ClampMax = "2000.0"))
	float InteractRange = 300.0f;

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

	/** 根据 bOpen / bLocked 刷新门轴旋转与网格碰撞。 */
	void RefreshDoorVisuals();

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
};
