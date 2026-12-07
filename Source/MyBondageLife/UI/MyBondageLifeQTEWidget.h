// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MyBondageLifeQTEWidget.generated.h"

class APlayerController;
class UProgressBar;

/**
 * 挣扎 QTE 面板的 C++ 基类。
 *
 * WBP_QTE 继承本类并实现两个蓝图事件：
 *  - CreateQTEBlock(Sequence, OwningPlayer)：按方向数组生成箭头
 *    0 = 上，1 = 下，2 = 左，3 = 右
 *  - SuccessQTEClick()：一次正确点击后的表现反馈
 *
 * 进度条约定：WBP 里放一个名为 W_StruggleProgressBar 的 UProgressBar。
 */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeQTEWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintImplementableEvent, Category = "QTE")
	void CreateQTEBlock(const TArray<int32>& Sequence, APlayerController* OwningPlayer);

	UFUNCTION(BlueprintImplementableEvent, Category = "QTE")
	void SuccessQTEClick();

	/** 点错或时间耗尽时调用；C++ 会等 0.5 秒再关闭面板。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "QTE")
	void FailQTEClick();

	/** 每轮剩余时间比例（1 → 0）。 */
	UFUNCTION(BlueprintCallable, Category = "QTE")
	void SetStruggleProgress(float Percent);

protected:
	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> StruggleProgressBar;
};
