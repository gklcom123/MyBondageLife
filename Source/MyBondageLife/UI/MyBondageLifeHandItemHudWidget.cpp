// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeHandItemHudWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "UI/MyBondageLifeUIStyle.h"

namespace
{
	USizeBox* MakeCrosshairBar(UWidgetTree* Tree, float Width, float Height, float Angle)
	{
		USizeBox* Bar = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Bar->SetWidthOverride(Width);
		Bar->SetHeightOverride(Height);
		Bar->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		Bar->SetRenderTransformAngle(Angle);

		UBorder* Fill = Tree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Fill->SetBrushColor(FLinearColor::White);
		Fill->SetPadding(FMargin(0.0f));
		Bar->AddChild(Fill);
		return Bar;
	}
}

TSharedRef<SWidget> UMyBondageLifeHandItemHudWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"));
	}

	if (!IsDesignTime() && WidgetTree && !bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}

	return Super::RebuildWidget();
}

void UMyBondageLifeHandItemHudWidget::BuildLayout()
{
	UCanvasPanel* Root = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!Root)
	{
		Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("HandItemHudRoot"));
		WidgetTree->RootWidget = Root;
	}
	Root->SetVisibility(ESlateVisibility::HitTestInvisible);
	SetVisibility(ESlateVisibility::Collapsed);

	PromptText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PromptText"));
	PromptText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	PromptText->SetShadowOffset(FVector2D(1.0f, 1.0f));
	PromptText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	PromptText->SetFont(MyBondageLifeUI::FontWithEmoji(18));
	PromptText->SetText(FText::GetEmpty());
	if (UCanvasPanelSlot* TextSlot = Root->AddChildToCanvas(PromptText))
	{
		// Slightly to the right of the screen center.
		TextSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		TextSlot->SetAlignment(FVector2D(0.0f, 0.5f));
		TextSlot->SetPosition(FVector2D(34.0f, 0.0f));
		TextSlot->SetAutoSize(true);
	}
}

void UMyBondageLifeHandItemHudWidget::SetPrompt(const FString& Text)
{
	if (Text.IsEmpty())
	{
		HidePrompt();
		return;
	}

	if (PromptText)
	{
		PromptText->SetText(FText::FromString(Text));
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UMyBondageLifeHandItemHudWidget::HidePrompt()
{
	SetVisibility(ESlateVisibility::Collapsed);
}

TSharedRef<SWidget> UMyBondageLifeHandItemTargetMarkerWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"));
	}

	if (!IsDesignTime() && WidgetTree && !bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}

	return Super::RebuildWidget();
}

void UMyBondageLifeHandItemTargetMarkerWidget::BuildLayout()
{
	UCanvasPanel* Root = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!Root)
	{
		Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("TargetMarkerRoot"));
		WidgetTree->RootWidget = Root;
	}
	Root->SetVisibility(ESlateVisibility::HitTestInvisible);
	SetVisibility(ESlateVisibility::HitTestInvisible);

	// Diagonal (45°) X: a vertical + horizontal bar rotated together.
	for (const TPair<FVector2D, float>& BarSpec : {
		TPair<FVector2D, float>(FVector2D(4.0f, 30.0f), 45.0f),
		TPair<FVector2D, float>(FVector2D(30.0f, 4.0f), 45.0f) })
	{
		USizeBox* Bar = MakeCrosshairBar(WidgetTree, BarSpec.Key.X, BarSpec.Key.Y, BarSpec.Value);
		if (UCanvasPanelSlot* BarSlot = Root->AddChildToCanvas(Bar))
		{
			BarSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			BarSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			BarSlot->SetPosition(FVector2D(0.0f, 0.0f));
			BarSlot->SetAutoSize(true);
		}
	}
}
