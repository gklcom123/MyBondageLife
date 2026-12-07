// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeOutfitItemWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"

void UMyBondageLifeOutfitItemWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (WidgetTree)
	{
		if (!Button)
		{
			Button = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_BtnImg")));
			if (Button)
			{
				Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeOutfitItemWidget::HandleButtonClicked);
			}
		}
		if (!NameText)
		{
			NameText = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Name")));
		}
	}
}

void UMyBondageLifeOutfitItemWidget::SetupItem(FName InItemId, const FString& DisplayName, bool bOwned, UTexture2D* Icon)
{
	ItemId = InItemId;

	if (!Button && WidgetTree)
	{
		Button = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_BtnImg")));
		if (Button)
		{
			Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeOutfitItemWidget::HandleButtonClicked);
		}
	}
	if (!NameText && WidgetTree)
	{
		NameText = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Name")));
	}

	if (NameText)
	{
		NameText->SetText(FText::FromString(bOwned ? DisplayName : DisplayName + TEXT("（未购买）")));
	}
	if (Button)
	{
		Button->SetIsEnabled(bOwned);
	}
	if (Icon)
	{
		RefreshImage(Icon);
	}
}

void UMyBondageLifeOutfitItemWidget::HandleButtonClicked()
{
	OnPicked.Broadcast(ItemId);
}
