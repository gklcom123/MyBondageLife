// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MyBondageLifeFurnitureBase.generated.h"

class USceneComponent;
class AMyBondageLifeCharacter;
class USoundBase;
class UWorld;


class UAnimMontage;

/**
 * 固定式家具父类（牢笼等）。
 *
 * 继承者在蓝图里配置：
 *  - InteractionPoint：人物被固定的位置与朝向（自身朝向）
 *  - Anmi：交互期间循环播放的动画蒙太奇
 *  - Name：界面显示名（W_InterFurniture_Name）
 *  - FurnitureId：服务端持久化用的稳定 ID（留空则回退 Actor 名称）
 */
UCLASS(Blueprintable)
class MYBONDAGELIFE_API AMyBondageLifeFurnitureBase : public AActor
{
	GENERATED_BODY()

public:
	AMyBondageLifeFurnitureBase();

	/** 交互时按人物身高倍率缩放整个家具，退出时恢复摆放尺寸。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Furniture", meta = (DisplayName = "ScaleAdapt"))
	bool ScaleAdapt = false;

	void AdaptToOccupant(AMyBondageLifeCharacter* Occupant);
	void ReleaseOccupantScale(const AMyBondageLifeCharacter* Occupant);

	/** 人物被固定到的位置（用它的朝向）。 */
	UFUNCTION(BlueprintPure, Category = "Furniture")
	FTransform GetInteractionTransform() const;

	/** 服务端持久化用的 ID：优先 FurnitureId，否则 Actor 名称。 */
	UFUNCTION(BlueprintPure, Category = "Furniture")
	FString GetFurnitureKey() const;

	static AMyBondageLifeFurnitureBase* FindByKey(UWorld* World, const FString& Key);

	/** World-space marker at the feet of the exiting character. */
	const USceneComponent* FindExitPoint() const;

	UFUNCTION(BlueprintPure, Category = "Furniture")
	FString GetFurnitureDisplayName() const { return Name.IsEmpty() ? GetName() : Name; }

	UFUNCTION(BlueprintPure, Category = "Furniture")
	float GetLibido() const { return Libido; }

	UFUNCTION(BlueprintPure, Category = "Furniture")
	USoundBase* GetSound() const { return Sound; }

	UFUNCTION(BlueprintPure, Category = "Furniture")
	bool GetIgnoreHeelOffset() const { return bIgnoreHeelOffset; }

	UFUNCTION(BlueprintPure, Category = "Furniture")
	UAnimMontage* GetInteractionMontage() const { return Anmi; }

	/** 交互判定点（InteractionPoint 的世界坐标）。 */
	UFUNCTION(BlueprintPure, Category = "Furniture")
	FVector GetInteractionLocation() const;

	/** 相机组件：优先变量，否则按名字 InteractionCamera 查找。 */
	UFUNCTION(BlueprintPure, Category = "Furniture")
	USceneComponent* GetInteractionCameraComponent() const;

public:
	/**
	 * 人物固定点：在**子蓝图**里自己放一个 SceneComponent（名字随意），
	 * 然后把它的引用赋给这个变量即可。父类不创建任何组件，避免与子蓝图同名冲突。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Furniture")
	TObjectPtr<USceneComponent> InteractionPointOverride;

	/** 交互时用于接管视角的相机位置（子蓝图里放一个 Camera/Scene 组件后赋值）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Furniture")
	TObjectPtr<USceneComponent> InteractionCameraOverride;

	/** 交互期间循环播放的蒙太奇。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Furniture")
	TObjectPtr<UAnimMontage> Anmi;

	/** 界面显示名。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Furniture")
	FString Name;

	/** 稳定 ID（1–64 位字母数字下划线）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Furniture")
	FName FurnitureId;

	/** 交互期间额外提供的性欲值增长（与拘束 Libido 相加）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Furniture")
	float Libido = 0.0f;

	/** 交互期间忽略衣物高跟鞋的身高偏移。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Furniture")
	bool bIgnoreHeelOffset = false;

	/** 交互期间循环播放的音效（一般是 SoundCue）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Furniture")
	TObjectPtr<USoundBase> Sound;

	/** 交互距离（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Furniture")
	float InteractRange = 220.0f;

	/** 互动时临时失效的拘束槽位（Enum_RestraintSlot）；这些槽不渲染、也不产生效果。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Furniture", meta = (GetOptions = "GetRestraintSlotOptions"))
	TArray<FName> IgnoreRestraintPart;

	/** 便捷读取：转成槽位索引数组。 */
	UFUNCTION(BlueprintPure, Category = "Furniture")
	TArray<uint8> GetIgnoredRestraintSlots() const;

	/** Details 面板下拉选项（Enum_RestraintSlot 的显示名）。 */
	UFUNCTION()
	TArray<FString> GetRestraintSlotOptions() const;

private:
	TWeakObjectPtr<AMyBondageLifeCharacter> ScaleOccupant;
	TOptional<FVector> OriginalScale;
};
