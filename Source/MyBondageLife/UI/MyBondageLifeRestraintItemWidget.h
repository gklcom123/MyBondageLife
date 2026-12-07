// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MyBondageLifeRestraintItemWidget.generated.h"

class UButton;
class UTextBlock;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyBondageLifeRestraintItemPicked, FName, ItemId);

/**
 * 拘束选择面板里的单个道具格子（WBP_RestraintItem 的父类）。
 *
 * 蓝图里需要：
 *  - W_BtnImg：按钮（点击穿戴）
 *  - W_Name：道具名文本
 */
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeRestraintItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeConstruct() override;

	/** 初始化：道具 Id、显示名、是否已拥有（未拥有时按钮不可点）。 */
	void SetupItem(FName InItemId, const FString& DisplayName, bool bOwned, UTexture2D* Icon = nullptr);

	FName GetItemId() const { return ItemId; }

	/** 蓝图里把传入的纹理贴到 W_BtnImg。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Restraint")
	void RefreshImage(UTexture2D* Icon);

	UPROPERTY(BlueprintAssignable, Category = "Restraint")
	FMyBondageLifeRestraintItemPicked OnPicked;

protected:
	UFUNCTION()
	void HandleButtonClicked();

	UPROPERTY(Transient)
	TObjectPtr<UButton> Button;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> NameText;

	FName ItemId;
};
