// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeBgmListWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Core/MyBondageLifeBgmCatalog.h"
#include "MyBondageLifeUIStyle.h"

TSharedRef<SWidget> UMyBondageLifeBgmListWidget::RebuildWidget()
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

void UMyBondageLifeBgmListWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (WidgetTree)
	{
		if (!ListBox)
		{
			ListBox = Cast<UVerticalBox>(WidgetTree->FindWidget(TEXT("W_ListBox")));
		}
		if (!CloseButton)
		{
			CloseButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Close")));
			if (CloseButton)
			{
				CloseButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeBgmListWidget::HandleCloseClicked);
			}
		}
	}
}

void UMyBondageLifeBgmListWidget::BuildLayout()
{
	UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("BgmRoot"));
	WidgetTree->RootWidget = Canvas;

	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BgmPanel"));
	Panel->SetBrushColor(FLinearColor(0.06f, 0.06f, 0.08f, 0.94f));
	Panel->SetPadding(FMargin(16.0f));
	if (UCanvasPanelSlot* PanelSlot = Canvas->AddChildToCanvas(Panel))
	{
		PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetSize(FVector2D(520.0f, 560.0f));
	}

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("BgmColumn"));
	Panel->SetContent(Column);

	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BgmTitle"));
	Title->SetText(FText::FromString(TEXT("\u623F\u95F4\u97F3\u4E50")));
	Title->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	{
		FSlateFontInfo Font = Title->GetFont();
		Font.Size = 30;
		Font.FontObject = MyBondageLifeUI::LoadUIFont();
		Title->SetFont(Font);
	}
	Column->AddChildToVerticalBox(Title);

	ListBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("W_ListBox"));
	Column->AddChildToVerticalBox(ListBox);

	CloseButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("W_Close"));
	UTextBlock* CloseText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BgmCloseText"));
	CloseText->SetText(FText::FromString(TEXT("\u5173\u95ED")));
	CloseText->SetJustification(ETextJustify::Center);
	CloseButton->AddChild(CloseText);
	CloseButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeBgmListWidget::HandleCloseClicked);
	Column->AddChildToVerticalBox(CloseButton);
}

void UMyBondageLifeBgmListWidget::OpenForBgm(int32 CurrentBgmId)
{
	CurrentId = CurrentBgmId;
	RebuildList();
	SetVisibility(ESlateVisibility::Visible);
}

void UMyBondageLifeBgmListWidget::ClosePanel()
{
	SetVisibility(ESlateVisibility::Collapsed);
}

void UMyBondageLifeBgmListWidget::HandleCloseClicked()
{
	ClosePanel();
}

void UMyBondageLifeBgmListWidget::RebuildList()
{
	if (!ListBox) { return; }
	ListBox->ClearChildren();

	for (const FMyBondageLifeBgmItem& Item : FMyBondageLifeBgmCatalog::GetItems())
	{
		UButton* Row = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("W_Name"));
		Label->SetText(FText::FromString(Item.Name.IsEmpty() ? FString::Printf(TEXT("#%d"), Item.Id) : Item.Name));
		Label->SetJustification(ETextJustify::Center);
		Row->AddChild(Label);

		const bool bPlaying = (Item.Id == CurrentId);
		Row->SetIsEnabled(!bPlaying);
		if (UButton* Button = Row)
		{
			Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeBgmListWidget::HandleCloseClicked);
		}
		if (UVerticalBoxSlot* RowSlot = ListBox->AddChildToVerticalBox(Row))
		{
			RowSlot->SetPadding(FMargin(2.0f, 3.0f));
		}
	}
}
void UMyBondageLifeBgmRowProxy::HandleClicked()
{
	if (Owner)
	{
		Owner->OnBgmChosen.Broadcast(BgmId);
		Owner->ClosePanel();
	}
}