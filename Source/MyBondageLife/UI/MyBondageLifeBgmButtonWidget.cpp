// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeBgmButtonWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Core/MyBondageLifeAudioSubsystem.h"
#include "Engine/GameInstance.h"
#include "MyBondageLifeUIStyle.h"
#include "Components/PanelWidget.h"
#include "MyBondageLife.h"

TSharedRef<SWidget> UMyBondageLifeBgmButtonWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"));
	}
	if (!IsDesignTime() && WidgetTree && !bBuilt && !WidgetTree->RootWidget)
	{
		bBuilt = true;
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UMyBondageLifeBgmButtonWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (WidgetTree)
	{
		if (!NameText) { NameText = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Name"))); }
		if (!ConfirmButton)
		{
			ConfirmButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Confirm")));
			if (ConfirmButton) { ConfirmButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeBgmButtonWidget::HandleConfirmClicked); }
		}
	}
	if (NameText) { NameText->SetText(FText::FromString(BgmName)); }
	if (ConfirmButton) { ConfirmButton->SetIsEnabled(!bIsCurrent); }
}

void UMyBondageLifeBgmButtonWidget::BuildLayout()
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Row"));
	WidgetTree->RootWidget = Row;

	NameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("W_Name"));
	NameText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	{
		FSlateFontInfo Font = NameText->GetFont();
		Font.Size = 24;
		Font.FontObject = MyBondageLifeUI::LoadUIFont();
		NameText->SetFont(Font);
	}
	if (UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(NameText))
	{
		NameSlot->SetPadding(FMargin(4.0f, 2.0f));
		NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	ConfirmButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("W_Confirm"));
	UTextBlock* ConfirmText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	ConfirmText->SetText(FText::FromString(TEXT("\u9009\u62E9")));
	ConfirmButton->AddChild(ConfirmText);
	ConfirmButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeBgmButtonWidget::HandleConfirmClicked);
	Row->AddChildToHorizontalBox(ConfirmButton);
}

void UMyBondageLifeBgmButtonWidget::Setup(int32 InBgmId, const FString& InName, bool bPlaying)
{
	BgmId = InBgmId;
	BgmName = InName;
	bIsCurrent = bPlaying;
	if (NameText) { NameText->SetText(FText::FromString(BgmName)); }
	if (ConfirmButton) { ConfirmButton->SetIsEnabled(!bIsCurrent); }
	if (ConfirmButton) { ConfirmButton->SetIsEnabled(!bIsCurrent); }
}

void UMyBondageLifeBgmButtonWidget::HandleConfirmClicked()
{
	OnChosen.Broadcast(BgmId);
}
FReply UMyBondageLifeBgmButtonWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!bIsCurrent && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		if (UGameInstance* GameInstance = GetGameInstance())
		{
			if (UMyBondageLifeAudioSubsystem* Audio = GameInstance->GetSubsystem<UMyBondageLifeAudioSubsystem>())
			{
				Audio->PlayUIButtonClick();
			}
		}
		HandleConfirmClicked();
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}
