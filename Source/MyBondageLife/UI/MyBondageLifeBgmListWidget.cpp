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
#include "UI/MyBondageLifeBgmButtonWidget.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Blueprint.h"
#include "UObject/ConstructorHelpers.h"

UMyBondageLifeBgmListWidget::UMyBondageLifeBgmListWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FClassFinder<UMyBondageLifeBgmButtonWidget> RowCls(TEXT("/Game/UI/WBP_BGM_Button"));
	if (RowCls.Succeeded())
	{
		RowButtonClass = RowCls.Class;
	}
}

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
	SetIsFocusable(true);
	SetKeyboardFocus();
}

void UMyBondageLifeBgmListWidget::ClosePanel()
{
	SetVisibility(ESlateVisibility::Collapsed);
	OnPanelClosed.Broadcast();
}

void UMyBondageLifeBgmListWidget::HandleCloseClicked()
{
	ClosePanel();
}

void UMyBondageLifeBgmListWidget::RebuildList()
{
	if (!ListBox) { return; }
	ListBox->ClearChildren();
	RowButtons.Reset();

	UClass* ButtonClass = RowButtonClass ? RowButtonClass.Get() : nullptr;
	if (!ButtonClass)
	{
		ButtonClass = LoadClass<UMyBondageLifeBgmButtonWidget>(nullptr, TEXT("/Game/UI/WBP_BGM_Button.WBP_BGM_Button_C"));
	}
	if (!ButtonClass)
	{
		IAssetRegistry& Registry = FAssetRegistryModule::GetRegistry();
		TArray<FAssetData> Assets;
		Registry.GetAssetsByClass(UBlueprint::StaticClass()->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.AssetName == FName(TEXT("WBP_BGM_Button")))
			{
				ButtonClass = LoadClass<UMyBondageLifeBgmButtonWidget>(nullptr, *(Asset.GetObjectPathString() + TEXT("_C")));
				if (ButtonClass) { break; }
			}
		}
	}
	if (!ButtonClass) { ButtonClass = UMyBondageLifeBgmButtonWidget::StaticClass(); }

	for (const FMyBondageLifeBgmItem& Item : FMyBondageLifeBgmCatalog::GetItems())
	{
		UMyBondageLifeBgmButtonWidget* RowWidget = CreateWidget<UMyBondageLifeBgmButtonWidget>(this, ButtonClass);
		if (!RowWidget) { continue; }
		RowWidget->ClearFlags(RF_Transactional);
		RowWidget->SetFlags(RF_Transient);
		RowWidget->Setup(Item.Id, Item.Name.IsEmpty() ? FString::Printf(TEXT("#%d"), Item.Id) : Item.Name, Item.Id == CurrentId);
		RowWidget->OnChosen.AddUniqueDynamic(this, &UMyBondageLifeBgmListWidget::HandleButtonChosen);
		if (UVerticalBoxSlot* RowSlot = ListBox->AddChildToVerticalBox(RowWidget))
		{
			RowSlot->SetPadding(FMargin(2.0f, 3.0f));
		}
		RowButtons.Add(RowWidget);
	}
}

void UMyBondageLifeBgmListWidget::HandleButtonChosen(int32 InBgmId)
{
	CurrentId = InBgmId;
	OnBgmChosen.Broadcast(InBgmId);
	RebuildList();
}
void UMyBondageLifeBgmRowProxy::HandleClicked()
{
	if (Owner)
	{
		Owner->OnBgmChosen.Broadcast(BgmId);
		Owner->ClosePanel();
	}
}
FReply UMyBondageLifeBgmListWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		ClosePanel();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}