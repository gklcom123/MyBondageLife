// Copyright Epic Games, Inc. All Rights Reserved.

#include "MainSceneWidget.h"
#include "MyBondageLifePatreonWidget.h"
#include "MyBondageLifeRedeemCodeWidget.h"
#include "MyBondageLifeGiftCardWidget.h"

#include "Components/MultiLineEditableTextBox.h"




#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"



#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "MyBondageLifeUIStyle.h"

#include "Blueprint/WidgetTree.h"
#include "MyBondageLifePlayerController.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "DataTableUtils.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Core/MyBondageLifeEOSSubsystem.h"
#include "Kismet/KismetSystemLibrary.h"
#include "MyBondageLife.h"
#include "Network/MyBondageLifeLanDiscoverySubsystem.h"
#include "Network/MyBondageLifeRoomSubsystem.h"
#include "Network/MyBondageLifeSessionSubsystem.h"
#include "TimerManager.h"

#include "UI/MyBondageLifePasswordDialog.h"



static FString ReadInputText(UWidget* W)
{
	if (UEditableTextBox* Single = Cast<UEditableTextBox>(W)) { return Single->GetText().ToString(); }
	if (UMultiLineEditableTextBox* Multi = Cast<UMultiLineEditableTextBox>(W)) { return Multi->GetText().ToString(); }
	return FString();
}

static void SetInputText(UWidget* W, const FString& Value)
{
	if (UEditableTextBox* Single = Cast<UEditableTextBox>(W)) { Single->SetText(FText::FromString(Value)); return; }
	if (UMultiLineEditableTextBox* Multi = Cast<UMultiLineEditableTextBox>(W)) { Multi->SetText(FText::FromString(Value)); }
}
static UWidget* FindWidgetDeep(UWidgetTree* Tree, const TCHAR* Name);



static UWidget* FindWidgetDeep(UWidgetTree* Tree, const TCHAR* Name)
{
	if (!Tree) { return nullptr; }
	TArray<UWidget*> All;
	Tree->GetAllWidgets(All);
	for (UWidget* W : All)
	{
		if (W && W->GetName() == Name) { return W; }
	}
	return nullptr;
}


namespace
{
	constexpr bool bPatreonEntryEnabled = false;
	constexpr float MenuButtonWidth = 420.0f;
	constexpr float MenuButtonHeight = 64.0f;
	constexpr float RoomBrowserWidth = 900.0f;
	constexpr float RoomListHeight = 360.0f;
	constexpr float RoomBrowserRefreshSeconds = 5.0f;
	constexpr float RoomBrowserLocalRefreshSeconds = 0.5f;
}

// ---------------------------------------------------------------------------
// Row click helper
// ---------------------------------------------------------------------------

void UMyBondageLifeRoomRowAction::HandleClicked()
{
	if (UMainSceneWidget* Owner = OwnerWidget.Get())
	{
		Owner->JoinRoomByIndex(RoomIndex);
	}
}

// ---------------------------------------------------------------------------
// Main scene
// ---------------------------------------------------------------------------

UMainSceneWidget::UMainSceneWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetVisibility(ESlateVisibility::Visible);
}

TSharedRef<SWidget> UMainSceneWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"));
	}

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
		BuildRoomBrowser();
		// 不再创建第二套"正在加入房间"面板：连接进度统一由 RoomSubsystem 的 Slate 覆层显示（带倒计时）。
	}

	return Super::RebuildWidget();
}

void UMainSceneWidget::BuildLayout()
{
	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
	Backdrop->SetBrushColor(FLinearColor(0.02f, 0.02f, 0.03f, 0.92f));
	if (UCanvasPanelSlot* BackdropSlot = RootCanvas->AddChildToCanvas(Backdrop))
	{
		BackdropSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		BackdropSlot->SetOffsets(FMargin(0.0f));
		BackdropSlot->SetZOrder(0);
	}

	UVerticalBox* CenterBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("CenterBox"));
	if (UCanvasPanelSlot* CenterSlot = RootCanvas->AddChildToCanvas(CenterBox))
	{
		CenterSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		CenterSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CenterSlot->SetAutoSize(true);
		CenterSlot->SetZOrder(1);
	}

	// Title
	UTextBlock* TitleLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TitleLabel"));
	TitleLabel->SetText(FText::FromString(TEXT("\u4E3B\u83DC\u5355")));
	TitleLabel->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	TitleLabel->SetJustification(ETextJustify::Center);
	{
		FSlateFontInfo TitleFont = TitleLabel->GetFont();
		TitleFont.Size = 48;
		TitleFont.FontObject = MyBondageLifeUI::LoadUIFont();
		TitleLabel->SetFont(TitleFont);
	}
	if (UVerticalBoxSlot* BoxSlot = CenterBox->AddChildToVerticalBox(TitleLabel))
	{
		BoxSlot->SetHorizontalAlignment(HAlign_Center);
		BoxSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
	}

	// "当前账号：xxx"
	AccountLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("AccountLabel"));
	AccountLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.74f, 0.82f)));
	AccountLabel->SetJustification(ETextJustify::Center);
	{
		FSlateFontInfo AccountFont = AccountLabel->GetFont();
		AccountFont.Size = 18;
		AccountFont.FontObject = MyBondageLifeUI::LoadUIFont();
		AccountLabel->SetFont(AccountFont);
	}
	if (UVerticalBoxSlot* BoxSlot = CenterBox->AddChildToVerticalBox(AccountLabel))
	{
		BoxSlot->SetHorizontalAlignment(HAlign_Center);
		BoxSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 36.0f));
	}

	// 创建房间
	UButton* CreateRoomButton = CreateMenuButton(CenterBox, TEXT("\u521B\u5EFA\u623F\u95F4"), MenuButtonHeight, true);
	CreateRoomButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleCreateRoomClicked);

	if (UMyBondageLifeRoomSubsystem::IsDedicatedPreviewEnabled())
	{
		UButton* MyServersButton = CreateMenuButton(CenterBox, TEXT("我的服务器"), MenuButtonHeight, true);
		MyServersButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleMyServersClicked);
	}

	// 加入游戏
	UButton* JoinGameButton = CreateMenuButton(CenterBox, TEXT("\u52A0\u5165\u6E38\u620F"), MenuButtonHeight, true);
	JoinGameButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleJoinGameClicked);

#if WITH_EDITOR
	// 创建本地房间（局域网，测试用，不依赖服务器）
	UButton* CreateLocalRoomButton = CreateMenuButton(CenterBox, TEXT("\u521B\u5EFA\u672C\u5730\u623F\u95F4"), MenuButtonHeight, true);
	CreateLocalRoomButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleCreateLocalRoomClicked);

	// 加入本地房间（局域网房间列表）
	UButton* JoinLocalRoomButton = CreateMenuButton(CenterBox, TEXT("\u52A0\u5165\u672C\u5730\u623F\u95F4"), MenuButtonHeight, true);
	JoinLocalRoomButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleJoinLocalRoomClicked);
#endif

	// 游戏设置
	if (bPatreonEntryEnabled)
	{
		UButton* PatreonButton = CreateMenuButton(CenterBox, TEXT("Patreon会员"), MenuButtonHeight, true);
		PatreonButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandlePatreonClicked);
	}

	UButton* RedeemCodeButton = CreateMenuButton(CenterBox, TEXT("兑换码"), MenuButtonHeight, true);
	RedeemCodeButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleRedeemCodeClicked);

	UButton* GiftCardButton = CreateMenuButton(CenterBox, TEXT("礼品兑换"), MenuButtonHeight, true);
	GiftCardButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleGiftCardClicked);

	UButton* SettingsButton = CreateMenuButton(CenterBox, TEXT("\u6E38\u620F\u8BBE\u7F6E"), MenuButtonHeight, true);
	SettingsButton->SetToolTipText(FText::FromString(TEXT("\u5C1A\u672A\u5B9E\u73B0")));
	SettingsButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleSettingsClicked);

	UButton* LogoutButton = CreateMenuButton(CenterBox, TEXT("退出登录"), MenuButtonHeight, true);
	LogoutButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleLogoutClicked);

	// 离开游戏: closes the game process.
	UButton* QuitButton = CreateMenuButton(CenterBox, TEXT("\u79BB\u5F00\u6E38\u620F"), MenuButtonHeight, true);
	QuitButton->SetToolTipText(FText::FromString(TEXT("\u5173\u95ED\u6E38\u620F\u8FDB\u7A0B")));
	QuitButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleQuitClicked);

	RefreshAccountLabel();
}

UButton* UMainSceneWidget::CreateMenuButton(UVerticalBox* Parent, const FString& LabelText, float Height, bool bInteractive)
{
	USizeBox* ButtonSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ButtonSize->SetWidthOverride(MenuButtonWidth);
	ButtonSize->SetHeightOverride(Height);

	if (UVerticalBoxSlot* BoxSlot = Parent->AddChildToVerticalBox(ButtonSize))
	{
		BoxSlot->SetHorizontalAlignment(HAlign_Center);
		BoxSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
	}

	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	Button->SetIsEnabled(bInteractive);
	ButtonSize->AddChild(Button);

	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Label->SetText(FText::FromString(LabelText));
	Label->SetJustification(ETextJustify::Center);
	Label->SetColorAndOpacity(FSlateColor(bInteractive
		? FLinearColor(0.02f, 0.02f, 0.02f)
		: FLinearColor(0.45f, 0.45f, 0.48f)));
	{
		FSlateFontInfo LabelFont = Label->GetFont();
		LabelFont.Size = 26;
		LabelFont.FontObject = MyBondageLifeUI::LoadUIFont();
		Label->SetFont(LabelFont);
	}
	Button->AddChild(Label);

	return Button;
}

void UMainSceneWidget::BuildRoomBrowser()
{
	RoomBrowser = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RoomBrowser"));
	RoomBrowser->SetBrushColor(FLinearColor(0.01f, 0.02f, 0.04f, 0.97f));
	RoomBrowser->SetHorizontalAlignment(HAlign_Center);
	RoomBrowser->SetVerticalAlignment(VAlign_Center);

	if (UCanvasPanelSlot* BrowserSlot = RootCanvas->AddChildToCanvas(RoomBrowser))
	{
		BrowserSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		BrowserSlot->SetOffsets(FMargin(0.0f));
		BrowserSlot->SetZOrder(10);
	}

	RoomBrowser->SetVisibility(ESlateVisibility::Collapsed);

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RoomBrowserColumn"));
	RoomBrowser->AddChild(Column);

	// Header: title + refresh + close
	UHorizontalBox* HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("RoomBrowserHeader"));
	if (UVerticalBoxSlot* HeaderSlot = Column->AddChildToVerticalBox(HeaderRow))
	{
		HeaderSlot->SetHorizontalAlignment(HAlign_Center);
		HeaderSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
	}

	RoomBrowserTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RoomBrowserTitle"));
	RoomBrowserTitle->SetText(FText::FromString(TEXT("\u623F\u95F4\u5217\u8868")));
	RoomBrowserTitle->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	{
		FSlateFontInfo HeaderFont = RoomBrowserTitle->GetFont();
		HeaderFont.Size = 30;
		HeaderFont.FontObject = MyBondageLifeUI::LoadUIFont();
		RoomBrowserTitle->SetFont(HeaderFont);
	}
	if (UHorizontalBoxSlot* LabelSlot = HeaderRow->AddChildToHorizontalBox(RoomBrowserTitle))
	{
		LabelSlot->SetPadding(FMargin(0.0f, 0.0f, 40.0f, 0.0f));
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}

	auto AddHeaderButton = [this, HeaderRow](const FString& Label, UButton** OutButton)
	{
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Size->SetWidthOverride(110.0f);
		Size->SetHeightOverride(44.0f);
		if (UHorizontalBoxSlot* SizeSlot = HeaderRow->AddChildToHorizontalBox(Size))
		{
			SizeSlot->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
			SizeSlot->SetVerticalAlignment(VAlign_Center);
		}

		UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		Size->AddChild(Button);

		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Text->SetText(FText::FromString(Label));
		Text->SetJustification(ETextJustify::Center);
		Text->SetColorAndOpacity(FSlateColor(FLinearColor(0.02f, 0.02f, 0.02f)));
		{
			FSlateFontInfo TextFont = Text->GetFont();
			TextFont.Size = 18;
			TextFont.FontObject = MyBondageLifeUI::LoadUIFont();
			Text->SetFont(TextFont);
		}
		Button->AddChild(Text);

		*OutButton = Button;
	};

	UButton* RefreshButton = nullptr;
	UButton* CloseButton = nullptr;
	AddHeaderButton(TEXT("\u5237\u65B0"), &RefreshButton);
	AddHeaderButton(TEXT("\u5173\u95ED"), &CloseButton);
	RefreshButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleRefreshClicked);
	CloseButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleCloseBrowserClicked);

	// 搜索框：输入即筛选房间名。
	{
		USizeBox* SearchSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RoomSearchSize"));
		SearchSize->SetWidthOverride(RoomBrowserWidth);
		SearchSize->SetHeightOverride(46.0f);
		if (UVerticalBoxSlot* SearchSlot = Column->AddChildToVerticalBox(SearchSize))
		{
			SearchSlot->SetHorizontalAlignment(HAlign_Center);
			SearchSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
		}
		RoomSearchBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("RoomSearchBox"));
		RoomSearchBox->SetHintText(FText::FromString(TEXT("输入房间名进行搜索")));

		// 搜索框文字加深：浅色背景上用深色字，提示和输入都清晰。
		{
			FEditableTextBoxStyle SearchStyle = RoomSearchBox->GetWidgetStyle();
			SearchStyle.ForegroundColor = FSlateColor(FLinearColor(0.08f, 0.09f, 0.12f, 1.0f));
			SearchStyle.FocusedForegroundColor = FSlateColor(FLinearColor(0.02f, 0.02f, 0.03f, 1.0f));
			SearchStyle.ReadOnlyForegroundColor = FSlateColor(FLinearColor(0.15f, 0.16f, 0.20f, 1.0f));
			FSlateFontInfo SearchFont = SearchStyle.TextStyle.Font;
			SearchFont.Size = 20;
			SearchFont.FontObject = MyBondageLifeUI::LoadUIFont();
			SearchStyle.TextStyle.Font = SearchFont;
			RoomSearchBox->SetWidgetStyle(SearchStyle);
		}
		RoomSearchBox->OnTextChanged.AddDynamic(this, &UMainSceneWidget::HandleRoomSearchChanged);
		SearchSize->AddChild(RoomSearchBox);
	}

	// Room list
	USizeBox* ListSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RoomListSize"));
	ListSize->SetWidthOverride(RoomBrowserWidth);
	ListSize->SetHeightOverride(RoomListHeight);
	if (UVerticalBoxSlot* ListSlot = Column->AddChildToVerticalBox(ListSize))
	{
		ListSlot->SetHorizontalAlignment(HAlign_Center);
	}

	RoomListBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("RoomListBox"));
	ListSize->AddChild(RoomListBox);

	// 分页：上一页 / X/Y / 下一页
	{
		UHorizontalBox* PageRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("RoomPageRow"));
		if (UVerticalBoxSlot* PageSlot = Column->AddChildToVerticalBox(PageRow))
		{
			PageSlot->SetHorizontalAlignment(HAlign_Center);
			PageSlot->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 0.0f));
		}

		auto MakePageButton = [this, PageRow](const FString& Label, UButton** OutButton)
		{
			USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			Size->SetWidthOverride(100.0f);
			Size->SetHeightOverride(38.0f);
			if (UHorizontalBoxSlot* SizeSlot = PageRow->AddChildToHorizontalBox(Size))
			{
				SizeSlot->SetPadding(FMargin(8.0f, 0.0f));
			}
			UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
			UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			Text->SetText(FText::FromString(Label));
			Text->SetJustification(ETextJustify::Center);
			Text->SetColorAndOpacity(FSlateColor(FLinearColor(0.02f, 0.02f, 0.02f)));
			{
				FSlateFontInfo TextFont = Text->GetFont();
				TextFont.Size = 16;
				TextFont.FontObject = MyBondageLifeUI::LoadUIFont();
				Text->SetFont(TextFont);
			}
			Button->AddChild(Text);
			Size->AddChild(Button);
			*OutButton = Button;
		};

		UButton* PrevPageButton = nullptr;
		MakePageButton(TEXT("上一页"), &PrevPageButton);
		RoomPrevPageButton = PrevPageButton;
		RoomPrevPageButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleRoomPrevPage);

		RoomPageLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RoomPageLabel"));
		RoomPageLabel->SetText(FText::FromString(TEXT("1/1")));
		RoomPageLabel->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		RoomPageLabel->SetJustification(ETextJustify::Center);
		{
			FSlateFontInfo PageFont = RoomPageLabel->GetFont();
			PageFont.Size = 18;
			PageFont.FontObject = MyBondageLifeUI::LoadUIFont();
			RoomPageLabel->SetFont(PageFont);
		}
		if (UHorizontalBoxSlot* LabelSlot = PageRow->AddChildToHorizontalBox(RoomPageLabel))
		{
			LabelSlot->SetPadding(FMargin(16.0f, 0.0f));
			LabelSlot->SetVerticalAlignment(VAlign_Center);
		}

		UButton* NextPageButton = nullptr;
		MakePageButton(TEXT("下一页"), &NextPageButton);
		RoomNextPageButton = NextPageButton;
		RoomNextPageButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleRoomNextPage);
	}

	// Empty state / hint
	RoomListHint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RoomListHint"));
	RoomListHint->SetText(FText::FromString(TEXT(
		"\u6682\u65E0\u623F\u95F4\uFF0C\u70B9\u51FB\u300C\u5237\u65B0\u300D\u91CD\u8BD5\u2026")));
	RoomListHint->SetColorAndOpacity(FSlateColor(FLinearColor(0.65f, 0.68f, 0.75f)));
	RoomListHint->SetJustification(ETextJustify::Center);
	{
		FSlateFontInfo HintFont = RoomListHint->GetFont();
		HintFont.Size = 20;
		HintFont.FontObject = MyBondageLifeUI::LoadUIFont();
		RoomListHint->SetFont(HintFont);
	}
	if (UVerticalBoxSlot* HintSlot = Column->AddChildToVerticalBox(RoomListHint))
	{
		HintSlot->SetHorizontalAlignment(HAlign_Center);
		HintSlot->SetPadding(FMargin(0.0f, 18.0f, 0.0f, 0.0f));
	}

	UTextBlock* FooterHint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RoomBrowserFooter"));
	FooterHint->SetText(FText::FromString(TEXT(
		"\u70B9\u51FB\u623F\u95F4\u5373\u53EF\u52A0\u5165")));
	FooterHint->SetColorAndOpacity(FSlateColor(FLinearColor(0.5f, 0.53f, 0.6f)));
	FooterHint->SetJustification(ETextJustify::Center);
	{
		FSlateFontInfo FooterFont = FooterHint->GetFont();
		FooterFont.Size = 16;
		FooterFont.FontObject = MyBondageLifeUI::LoadUIFont();
		FooterHint->SetFont(FooterFont);
	}
	if (UVerticalBoxSlot* FooterSlot = Column->AddChildToVerticalBox(FooterHint))
	{
		FooterSlot->SetHorizontalAlignment(HAlign_Center);
		FooterSlot->SetPadding(FMargin(0.0f, 12.0f, 0.0f, 0.0f));
	}
}

void UMainSceneWidget::BuildConnectingOverlay()
{
	ConnectingOverlay = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ConnectingOverlay"));
	ConnectingOverlay->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	ConnectingOverlay->SetHorizontalAlignment(HAlign_Center);
	ConnectingOverlay->SetVerticalAlignment(VAlign_Center);
	ConnectingOverlay->SetVisibility(ESlateVisibility::Collapsed);

	if (UCanvasPanelSlot* OverlaySlot = RootCanvas->AddChildToCanvas(ConnectingOverlay))
	{
		OverlaySlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		OverlaySlot->SetOffsets(FMargin(0.0f));
		OverlaySlot->SetZOrder(30);
	}

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ConnectingBox"));
	ConnectingOverlay->AddChild(Box);

	ConnectingLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ConnectingLabel"));
	ConnectingLabel->SetText(FText::FromString(TEXT("\u6B63\u5728\u8FDE\u63A5\u623F\u95F4\u2026")));
	ConnectingLabel->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	ConnectingLabel->SetJustification(ETextJustify::Center);
	{
		FSlateFontInfo Font = ConnectingLabel->GetFont();
		Font.Size = 34;
		Font.FontObject = MyBondageLifeUI::LoadUIFont();
		ConnectingLabel->SetFont(Font);
	}
	if (UVerticalBoxSlot* LabelSlot = Box->AddChildToVerticalBox(ConnectingLabel))
	{
		LabelSlot->SetHorizontalAlignment(HAlign_Center);
		LabelSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
	}

	UTextBlock* Hint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Hint->SetText(FText::FromString(TEXT("\u8BF7\u7A0D\u5019\uFF0C\u6700\u591A\u7B49\u5F85 15 \u79D2")));
	Hint->SetColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.74f, 0.82f)));
	Hint->SetJustification(ETextJustify::Center);
	{
		FSlateFontInfo Font = Hint->GetFont();
		Font.Size = 18;
		Font.FontObject = MyBondageLifeUI::LoadUIFont();
		Hint->SetFont(Font);
	}
	if (UVerticalBoxSlot* HintSlot = Box->AddChildToVerticalBox(Hint))
	{
		HintSlot->SetHorizontalAlignment(HAlign_Center);
	}

	USizeBox* CancelSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	CancelSize->SetWidthOverride(180.0f);
	CancelSize->SetHeightOverride(48.0f);
	if (UVerticalBoxSlot* CancelSlot = Box->AddChildToVerticalBox(CancelSize))
	{
		CancelSlot->SetHorizontalAlignment(HAlign_Center);
		CancelSlot->SetPadding(FMargin(0.0f, 24.0f, 0.0f, 0.0f));
	}

	UButton* CancelButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	CancelSize->AddChild(CancelButton);
	CancelButton->OnClicked.AddDynamic(this, &UMainSceneWidget::HandleCancelJoinClicked);

	UTextBlock* CancelLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	CancelLabel->SetText(FText::FromString(TEXT("\u53D6\u6D88")));
	CancelLabel->SetJustification(ETextJustify::Center);
	CancelLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.02f, 0.02f, 0.02f)));
	{
		FSlateFontInfo Font = CancelLabel->GetFont();
		Font.Size = 20;
		Font.FontObject = MyBondageLifeUI::LoadUIFont();
		CancelLabel->SetFont(Font);
	}
	CancelButton->AddChild(CancelLabel);
}

void UMainSceneWidget::ShowConnecting()
{
	// 统一由 UMyBondageLifeRoomSubsystem 的 Slate 覆层显示连接进度（带 45 秒倒计时），
	// 这里不再弹自己的 UMG 面板，避免两套等待界面互相覆盖。
}

void UMainSceneWidget::HideConnecting()
{
	if (ConnectingOverlay)
	{
		ConnectingOverlay->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(JoinTimeoutTimer);
	}
}

void UMainSceneWidget::HandleJoinTimeout()
{
	if (!bJoinInProgress)
	{
		return;
	}

	UE_LOG(LogMyBondageLife, Warning, TEXT("MainScene: join timed out."));

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeRoomSubsystem* Rooms = GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>())
		{
			Rooms->CancelJoin();
		}
	}

	HideConnecting();
	bJoinInProgress = false;
	OpenRoomBrowser();

	if (RoomListHint)
	{
		RoomListHint->SetText(FText::FromString(TEXT("\u8FDE\u63A5\u8D85\u65F6\uFF0C\u8BF7\u91CD\u8BD5")));
		RoomListHint->SetVisibility(ESlateVisibility::Visible);
	}
}

void UMainSceneWidget::HandleCancelJoinClicked()
{
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeRoomSubsystem* Rooms = GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>())
		{
			Rooms->CancelJoin();
		}
	}

	HideConnecting();
	bJoinInProgress = false;
	OpenRoomBrowser();
}

void UMainSceneWidget::RefreshAccountLabel()
{
	if (!AccountLabel)
	{
		return;
	}

	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;

	const FString AccountName = (Account && Account->IsLoggedIn()) ? Account->GetAccountName() : FString(TEXT("---"));

	// "当前账号：<name>"
	AccountLabel->SetText(FText::FromString(FString::Printf(TEXT("\u5F53\u524D\u8D26\u53F7\uFF1A%s"), *AccountName)));
}

void UMainSceneWidget::NativeConstruct()
{
	Super::NativeConstruct();

	RefreshAccountLabel();

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeRoomSubsystem* Rooms = GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>())
		{
			Rooms->OnRoomsUpdated.AddDynamic(this, &UMainSceneWidget::HandleRoomsUpdated);
			Rooms->OnRoomListFailed.AddDynamic(this, &UMainSceneWidget::HandleRoomListFailed);
			Rooms->OnRoomsFailed.AddDynamic(this, &UMainSceneWidget::HandleRoomsFailed);
			Rooms->OnRoomJoined.AddDynamic(this, &UMainSceneWidget::HandleRoomJoined);
		}
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("MainScene: menu shown."));
}

void UMainSceneWidget::NativeDestruct()
{
	StopDedicatedStatusPolling();
	if (RoomInfoWidget)
	{
		RoomInfoWidget->RemoveFromParent();
		RoomInfoWidget = nullptr;
	}
	if (auto* Rooms = GetRoomService())
	{
		Rooms->OnRoomDetails.RemoveDynamic(this, &UMainSceneWidget::HandleDedicatedRoomDetails);
	}
	if (GiftCardPanel)
	{
		GiftCardPanel->RemoveFromParent();
		GiftCardPanel = nullptr;
	}
	if (RedeemCodePanel)
	{
		RedeemCodePanel->RemoveFromParent();
		RedeemCodePanel = nullptr;
	}
	if (PatreonPanel)
	{
		PatreonPanel->RemoveFromParent();
		PatreonPanel = nullptr;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RoomRefreshTimerHandle);
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeRoomSubsystem* Rooms = GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>())
		{
			Rooms->OnRoomsUpdated.RemoveDynamic(this, &UMainSceneWidget::HandleRoomsUpdated);
			Rooms->OnRoomListFailed.RemoveDynamic(this, &UMainSceneWidget::HandleRoomListFailed);
			Rooms->OnRoomsFailed.RemoveDynamic(this, &UMainSceneWidget::HandleRoomsFailed);
			Rooms->OnRoomJoined.RemoveDynamic(this, &UMainSceneWidget::HandleRoomJoined);
		}
	}

	Super::NativeDestruct();
}

void UMainSceneWidget::CreateRoom()
{
	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeSessionSubsystem* Session = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>()
		: nullptr;

	if (!Session)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("MainScene: session subsystem unavailable."));
		return;
	}

	UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>();
	UMyBondageLifeEOSSubsystem* EOS = GameInstance->GetSubsystem<UMyBondageLifeEOSSubsystem>();

	if (!EOS || !EOS->IsLoggedIn() || EOS->GetProductUserId().IsEmpty())
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("MainScene: EOS 尚未登录，无法创建房间。"));
		return;
	}

	FString RoomName = Account ? Account->GetDefaultRoomName() : FString(TEXT("Room"));
	if (!Session->GetRoomSettings().Name.IsEmpty()) { RoomName = Session->GetRoomSettings().Name; }

	Session->HostRoomWithEOS(RoomName, EOS->GetProductUserId());
}

void UMainSceneWidget::OpenRoomBrowser()
{
	if (!RoomBrowser)
	{
		return;
	}

	BrowserMode = ERoomBrowserMode::Server;
	bJoinInProgress = false;

	if (RoomBrowserTitle)
	{
		// "房间列表"
		RoomBrowserTitle->SetText(FText::FromString(TEXT("\u623F\u95F4\u5217\u8868")));
	}
	if (RoomListHint)
	{
		RoomListHint->SetText(FText::FromString(TEXT("\u6682\u65E0\u623F\u95F4\uFF0C\u70B9\u51FB\u300C\u5237\u65B0\u300D\u91CD\u8BD5\u2026")));
	}

	RoomBrowser->SetVisibility(ESlateVisibility::Visible);
	RebuildRoomRows();
	RefreshRoomList();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			RoomRefreshTimerHandle,
			FTimerDelegate::CreateUObject(this, &UMainSceneWidget::RefreshRoomList),
			RoomBrowserRefreshSeconds,
			true);
	}
}

void UMainSceneWidget::OpenLocalRoomBrowser()
{
	if (!RoomBrowser)
	{
		return;
	}

	BrowserMode = ERoomBrowserMode::Local;
	bJoinInProgress = false;

	if (RoomBrowserTitle)
	{
		// "本地房间列表"
		RoomBrowserTitle->SetText(FText::FromString(TEXT("\u672C\u5730\u623F\u95F4\u5217\u8868")));
	}
	if (RoomListHint)
	{
		// "暂未发现局域网房间…"
		RoomListHint->SetText(FText::FromString(TEXT("\u6682\u672A\u53D1\u73B0\u5C40\u57DF\u7F51\u623F\u95F4\u2026")));
	}

	RoomBrowser->SetVisibility(ESlateVisibility::Visible);
	RebuildRoomRows();

	if (UWorld* World = GetWorld())
	{
		// LAN discovery updates continuously; just re-read the list often.
		World->GetTimerManager().SetTimer(
			RoomRefreshTimerHandle,
			FTimerDelegate::CreateUObject(this, &UMainSceneWidget::RefreshRoomList),
			RoomBrowserLocalRefreshSeconds,
			true);
	}
}

void UMainSceneWidget::CloseRoomBrowser()
{
	if (RoomBrowser)
	{
		RoomBrowser->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RoomRefreshTimerHandle);
	}

	RowActions.Reset();
	DisplayedRooms.Reset();
	DisplayedLocalRooms.Reset();

	if (RoomListBox)
	{
		RoomListBox->ClearChildren();
	}
}

bool UMainSceneWidget::IsRoomBrowserOpen() const
{
	return RoomBrowser && RoomBrowser->GetVisibility() == ESlateVisibility::Visible;
}

void UMainSceneWidget::RebuildRoomRows()
{
	if (!RoomListBox)
	{
		return;
	}

	if (BrowserMode == ERoomBrowserMode::Local)
	{
		RebuildLocalRoomRows();
		return;
	}

	UGameInstance* GameInstance = GetGameInstance();
	const UMyBondageLifeRoomSubsystem* Rooms = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>()
		: nullptr;

	TArray<FMyBondageLifeServerRoom> NewRooms;
	if (Rooms)
	{
		NewRooms = Rooms->GetRooms();
	}

	// 搜索：按房间名即时筛选。
	if (!RoomFilterText.IsEmpty())
	{
		NewRooms = NewRooms.FilterByPredicate([this](const FMyBondageLifeServerRoom& Room)
		{
			return Room.RoomName.Contains(RoomFilterText, ESearchCase::IgnoreCase)
				|| Room.ToDisplayString().Contains(RoomFilterText, ESearchCase::IgnoreCase);
		});
	}

	// The list is polled twice per second. Rebuilding rows on every poll would
	// destroy the button under the cursor between mouse down and mouse up, so the
	// click could never complete. Only rebuild when the data actually changed.
	bool bSameAsDisplayed = NewRooms.Num() == DisplayedRooms.Num()
		&& RoomFilterText.Equals(LastBuiltRoomFilter, ESearchCase::CaseSensitive);
	if (bSameAsDisplayed)
	{
		for (int32 Index = 0; Index < NewRooms.Num(); ++Index)
		{
			if (NewRooms[Index].RoomId != DisplayedRooms[Index].RoomId ||
				NewRooms[Index].RoomName != DisplayedRooms[Index].RoomName ||
				NewRooms[Index].CurrentPlayers != DisplayedRooms[Index].CurrentPlayers)
			{
				bSameAsDisplayed = false;
				break;
			}
		}
	}

	if (bSameAsDisplayed)
	{
		RefreshRoomPageBar();
		return;
	}

	RoomListBox->ClearChildren();
	RowActions.Reset();
	DisplayedRooms = MoveTemp(NewRooms);
	LastBuiltRoomFilter = RoomFilterText;

	const int32 TotalPages = FMath::Max(1, FMath::DivideAndRoundUp(DisplayedRooms.Num(), RoomPageSize));
	RoomPage = FMath::Clamp(RoomPage, 0, TotalPages - 1);

	if (RoomListHint)
	{
		const bool bEmpty = DisplayedRooms.Num() == 0;
		RoomListHint->SetVisibility(bEmpty ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (bEmpty)
		{
			RoomListHint->SetText(FText::FromString(RoomFilterText.IsEmpty()
				? FString(TEXT("暂无房间，点击「刷新」重试…"))
				: FString(TEXT("没有找到匹配的房间"))));
		}
	}

	const int32 FirstIndex = RoomPage * RoomPageSize;
	const int32 LastIndex = FMath::Min(FirstIndex + RoomPageSize, DisplayedRooms.Num());
	for (int32 Index = FirstIndex; Index < LastIndex; ++Index)
	{
		const FMyBondageLifeServerRoom& Room = DisplayedRooms[Index];

		UMyBondageLifeRoomRowAction* RowAction = NewObject<UMyBondageLifeRoomRowAction>(this);
		RowAction->OwnerWidget = this;
		RowAction->RoomIndex = Index;
		RowActions.Add(RowAction);

		UButton* RowButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		RowButton->OnClicked.AddDynamic(RowAction, &UMyBondageLifeRoomRowAction::HandleClicked);
		if (Room.bIsFull) { RowButton->SetIsEnabled(false); }

		UTextBlock* RowLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		RowLabel->SetText(FText::FromString(Room.ToDisplayString()));
		RowLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.02f, 0.02f, 0.02f)));
		RowLabel->SetJustification(ETextJustify::Left);
		{
			FSlateFontInfo RowFont = RowLabel->GetFont();
			RowFont.Size = 20;
			RowFont.FontObject = MyBondageLifeUI::LoadUIFont();
			RowLabel->SetFont(RowFont);
		}
		RowButton->AddChild(RowLabel);

		// 固定行高，保证每页 5 行的高度一致。
		USizeBox* RowSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		RowSize->SetHeightOverride(62.0f);
		RowSize->AddChild(RowButton);
		if (UScrollBoxSlot* RowSlot = Cast<UScrollBoxSlot>(RoomListBox->AddChild(RowSize)))
		{
			RowSlot->SetPadding(FMargin(0.0f, 4.0f));
		}
	}

	RefreshRoomPageBar();
}

void UMainSceneWidget::RefreshRoomPageBar()
{
	const int32 TotalPages = FMath::Max(1, FMath::DivideAndRoundUp(DisplayedRooms.Num(), RoomPageSize));
	RoomPage = FMath::Clamp(RoomPage, 0, TotalPages - 1);
	if (RoomPageLabel)
	{
		RoomPageLabel->SetText(FText::FromString(FString::Printf(TEXT("%d/%d"), RoomPage + 1, TotalPages)));
	}
	if (RoomPrevPageButton)
	{
		RoomPrevPageButton->SetIsEnabled(RoomPage > 0);
	}
	if (RoomNextPageButton)
	{
		RoomNextPageButton->SetIsEnabled(RoomPage < TotalPages - 1);
	}
}

void UMainSceneWidget::HandleRoomSearchChanged(const FText& Text)
{
	RoomFilterText = Text.ToString().TrimStartAndEnd();
	RoomPage = 0;
	DisplayedRooms.Reset();
	RebuildRoomRows();
}

void UMainSceneWidget::HandleRoomPrevPage()
{
	if (RoomPage <= 0) { return; }
	--RoomPage;
	DisplayedRooms.Reset();
	RebuildRoomRows();
}

void UMainSceneWidget::HandleRoomNextPage()
{
	++RoomPage;
	DisplayedRooms.Reset();
	RebuildRoomRows();
}

void UMainSceneWidget::JoinRoomByIndex(int32 RoomIndex)
{
	if (bJoinInProgress)
	{
		return;
	}

	if (BrowserMode == ERoomBrowserMode::Local)
	{
		JoinLocalRoomByIndex(RoomIndex);
		return;
	}

	if (!DisplayedRooms.IsValidIndex(RoomIndex))
	{
		return;
	}

	const FMyBondageLifeServerRoom Room = DisplayedRooms[RoomIndex];
	JoinOnlineRoom(Room, RoomIndex);
}

void UMainSceneWidget::JoinOnlineRoom(const FMyBondageLifeServerRoom& Room, int32 RoomIndex)
{
	if (bJoinInProgress) { return; }
	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeRoomSubsystem* Rooms = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>()
		: nullptr;

	if (!Rooms)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("MainScene: room subsystem unavailable."));
		return;
	}

	// Only one travel at a time. Every extra ClientTravel leaves an EOS socket
	// behind; its deferred Close() kills the connection that finally succeeded.
	bJoinInProgress = true;
	CloseRoomBrowser();

	if (Room.bIsFull)
	{
		bJoinInProgress = false;
		if (GEngine) { GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Red, TEXT("[房间] 房间已满")); }
		return;
	}
	if (Room.bHasPassword)
	{
		PendingOnlineRoomIndex = RoomIndex;
		PendingOnlineRoomId = Room.RoomId;
		PendingOnlineRoomName = Room.RoomName;
		PendingOnlineRoomLanguage = Room.Language;
		PendingOnlineRoomVisitMode = Room.VisitMode;
		PendingOnlineRoomMaxPlayers = Room.MaxPlayers;
		if (!IsValid(OnlineRoomPasswordDialog))
		{
			OnlineRoomPasswordDialog = CreateWidget<UMyBondageLifePasswordDialog>(this, UMyBondageLifePasswordDialog::StaticClass());
		}
		if (OnlineRoomPasswordDialog)
		{
			OnlineRoomPasswordDialog->OnConfirmed.AddUniqueDynamic(this, &UMainSceneWidget::HandleOnlineRoomPasswordConfirmed);
			OnlineRoomPasswordDialog->OnCancelled.AddUniqueDynamic(this, &UMainSceneWidget::HandleOnlineRoomPasswordCancelled);
			if (!OnlineRoomPasswordDialog->IsInViewport()) { OnlineRoomPasswordDialog->AddToViewport(120); }
		}
		else
		{
			bJoinInProgress = false;
		}
		return;
	}
	if (UMyBondageLifeSessionSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr)
	{
		int32 ModeValue = Room.VisitMode == TEXT("admin") ? 1 : (Room.VisitMode == TEXT("admin_whitelist") ? 2 : 0);
		S->SetRoomDisplayMeta(Room.Language, ModeValue);
	}
	if (UMyBondageLifeSessionSubsystem* S2 = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr) { S2->SetJoinedRoomInfo(Room.RoomName, Room.MaxPlayers); }
	Rooms->JoinRoom(Room.RoomId);
}

void UMainSceneWidget::HandleCreateRoomClicked()
{
	if (UMyBondageLifeRoomSubsystem::IsDedicatedPreviewEnabled())
	{
		OpenDedicatedPanel(true);
		return;
	}
	OpenRoomInfoPanel(false);
}

void UMainSceneWidget::HandleJoinGameClicked()
{
	OpenRoomBrowser();
}

void UMainSceneWidget::HandlePatreonClicked()
{
	if (!bPatreonEntryEnabled) { return; }
	if (!PatreonPanel)
	{
		const auto PanelClass = LoadClass<UMyBondageLifePatreonWidget>(nullptr,
			TEXT("/Game/UI/WBP_PatreonPanel.WBP_PatreonPanel_C"));
		if (!PanelClass)
		{
			UE_LOG(LogMyBondageLife, Error, TEXT("Patreon: WBP_PatreonPanel is missing"));
			return;
		}
		PatreonPanel = CreateWidget<UMyBondageLifePatreonWidget>(this, PanelClass);
		if (!PatreonPanel) { return; }
		PatreonPanel->AddToViewport(140);
	}
	PatreonPanel->Open();
}

void UMainSceneWidget::HandleRedeemCodeClicked()
{
	if (!RedeemCodePanel)
	{
		const auto PanelClass = LoadClass<UMyBondageLifeRedeemCodeWidget>(nullptr,
			TEXT("/Game/UI/WBP_RedeemCodePanel.WBP_RedeemCodePanel_C"));
		if (!PanelClass)
		{
			UE_LOG(LogMyBondageLife, Error, TEXT("Redeem code: WBP_RedeemCodePanel is missing"));
			return;
		}
		RedeemCodePanel = CreateWidget<UMyBondageLifeRedeemCodeWidget>(this, PanelClass);
		if (!RedeemCodePanel) { return; }
		RedeemCodePanel->AddToViewport(140);
	}
	RedeemCodePanel->Open();
}

void UMainSceneWidget::HandleGiftCardClicked()
{
	if (!GiftCardPanel)
	{
		const auto PanelClass = LoadClass<UMyBondageLifeGiftCardWidget>(nullptr,
			TEXT("/Game/UI/WBP_GiftCardPanel.WBP_GiftCardPanel_C"));
		if (!PanelClass)
		{
			UE_LOG(LogMyBondageLife, Error, TEXT("Gift card: WBP_GiftCardPanel is missing"));
			return;
		}
		GiftCardPanel = CreateWidget<UMyBondageLifeGiftCardWidget>(this, PanelClass);
		if (!GiftCardPanel) { return; }
		GiftCardPanel->AddToViewport(140);
	}
	GiftCardPanel->Open();
}

void UMainSceneWidget::HandleSettingsClicked()
{
	if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
	{
		PC->ToggleSettings();
	}
}

void UMainSceneWidget::HandleLogoutClicked()
{
	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer());
	if (!Account || !Account->IsLoggedIn() || !PC)
	{
		return;
	}

	if (UMyBondageLifeSessionSubsystem* Session = GameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>())
	{
		Session->SetRoomSettings(FMyBondageLifeRoomSettings{});
	}
	Account->LogOut();
	PC->HideMainScene();
	PC->ShowLogin();
}

void UMainSceneWidget::HandleQuitClicked()
{
	UE_LOG(LogMyBondageLife, Log, TEXT("MainScene: 离开游戏 pressed, closing the game process."));

	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UMainSceneWidget::HandleRefreshClicked()
{
	RefreshRoomList();
}

void UMainSceneWidget::HandleCloseBrowserClicked()
{
	CloseRoomBrowser();
}

void UMainSceneWidget::RefreshRoomList()
{
	if (BrowserMode == ERoomBrowserMode::Local)
	{
		// The discovery subsystem refreshes itself; re-read its list.
		RebuildRoomRows();
		return;
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeRoomSubsystem* Rooms = GameInstance->GetSubsystem<UMyBondageLifeRoomSubsystem>())
		{
			Rooms->RefreshRooms();
		}
	}
}

void UMainSceneWidget::HandleRoomsUpdated(const TArray<FMyBondageLifeServerRoom>& Rooms)
{
	if (IsRoomBrowserOpen() && BrowserMode == ERoomBrowserMode::Server)
	{
		RebuildRoomRows();
	}
}

void UMainSceneWidget::HandleRoomListFailed(const FText& ErrorMessage)
{
	if (IsRoomBrowserOpen() && BrowserMode == ERoomBrowserMode::Server && RoomListHint)
	{
		RoomListHint->SetText(ErrorMessage);
		RoomListHint->SetVisibility(ESlateVisibility::Visible);
	}
}

void UMainSceneWidget::HandleRoomsFailed(const FText& ErrorMessage)
{
	UE_LOG(LogMyBondageLife, Warning, TEXT("MainScene: room request failed: %s"), *ErrorMessage.ToString());

	if (!bJoinInProgress || !PendingOnlineRoomId.IsEmpty())
	{
		ShowRoomInfoError(ErrorMessage.ToString());
		return;
	}

	HideConnecting();
	bJoinInProgress = false;

	// The browser is closed while joining; bring it back so the error is visible.
	if (RoomBrowser && RoomBrowser->GetVisibility() != ESlateVisibility::Visible)
	{
		OpenRoomBrowser();
	}

	if (RoomListHint)
	{
		RoomListHint->SetText(ErrorMessage);
		RoomListHint->SetVisibility(ESlateVisibility::Visible);
	}
}

void UMainSceneWidget::HandleRoomJoined(const FMyBondageLifeServerRoom& Room)
{
	// Stays true until travel succeeds or OnRoomsFailed fires. Resetting it here
	// (before ClientTravel) lets a second click tear down the pending EOS
	// connection while ICE is still checking.
	if (!bJoinInProgress)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("MainScene: duplicate room-joined event ignored."));
		return;
	}

	// 等待框保持到 travel 成功或失败（成功时地图切换会销毁本控件）。
	CloseRoomBrowser();

	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeSessionSubsystem* Session = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>()
		: nullptr;

	if (!Session)
	{
		bJoinInProgress = false;
		UE_LOG(LogMyBondageLife, Error, TEXT("MainScene: session subsystem unavailable."));
		return;
	}

	if (!Session->JoinServerRoom(Room))
	{
		bJoinInProgress = false;
		if (auto* Rooms = GetRoomService()) { Rooms->CancelJoin(); }
		ShowRoomInfoError(TEXT("无法开始房间连接"));
		UE_LOG(LogMyBondageLife, Error, TEXT("MainScene: JoinServerRoom rejected the travel."));
	}
}

// ---------------------------------------------------------------------------
// Local (LAN) rooms - test path, no backend involved
// ---------------------------------------------------------------------------

void UMainSceneWidget::CreateLocalRoom()
{
	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeSessionSubsystem* Session = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>()
		: nullptr;

	if (!Session)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("MainScene: session subsystem unavailable."));
		return;
	}

	UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>();
	FString RoomName = Account ? Account->GetDefaultRoomName() : FString(TEXT("Room"));
	if (!Session->GetRoomSettings().Name.IsEmpty()) { RoomName = Session->GetRoomSettings().Name; }

	UE_LOG(LogMyBondageLife, Log, TEXT("MainScene: creating a local (LAN) room '%s'."), *RoomName);

	// Listen server + UDP announcement, exactly like the original LAN flow.
	Session->HostRoom(RoomName);
}

void UMainSceneWidget::RebuildLocalRoomRows()
{
	if (!RoomListBox)
	{
		return;
	}

	UGameInstance* GameInstance = GetGameInstance();
	const UMyBondageLifeLanDiscoverySubsystem* Discovery = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeLanDiscoverySubsystem>()
		: nullptr;

	TArray<FMyBondageLifeRoomInfo> NewRooms;
	if (Discovery)
	{
		NewRooms = Discovery->GetDiscoveredRooms();
	}

	// Same change detection as the server list: rebuilding every poll would break
	// clicks by destroying the row between mouse down and mouse up.
	bool bSameAsDisplayed = NewRooms.Num() == DisplayedLocalRooms.Num();
	if (bSameAsDisplayed)
	{
		for (int32 Index = 0; Index < NewRooms.Num(); ++Index)
		{
			if (NewRooms[Index].RoomId != DisplayedLocalRooms[Index].RoomId ||
				NewRooms[Index].RoomName != DisplayedLocalRooms[Index].RoomName ||
				NewRooms[Index].CurrentPlayers != DisplayedLocalRooms[Index].CurrentPlayers)
			{
				bSameAsDisplayed = false;
				break;
			}
		}
	}

	if (bSameAsDisplayed)
	{
		return;
	}

	RoomListBox->ClearChildren();
	RowActions.Reset();
	DisplayedLocalRooms = MoveTemp(NewRooms);

	if (RoomListHint)
	{
		RoomListHint->SetVisibility(DisplayedLocalRooms.Num() == 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	for (int32 Index = 0; Index < DisplayedLocalRooms.Num(); ++Index)
	{
		const FMyBondageLifeRoomInfo& Room = DisplayedLocalRooms[Index];

		UMyBondageLifeRoomRowAction* RowAction = NewObject<UMyBondageLifeRoomRowAction>(this);
		RowAction->OwnerWidget = this;
		RowAction->RoomIndex = Index;
		RowActions.Add(RowAction);

		UButton* RowButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		RowButton->OnClicked.AddDynamic(RowAction, &UMyBondageLifeRoomRowAction::HandleClicked);
		if (Room.bIsFull) { RowButton->SetIsEnabled(false); }

		UTextBlock* RowLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		RowLabel->SetText(FText::FromString(Room.ToDisplayString()));
		RowLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.02f, 0.02f, 0.02f)));
		RowLabel->SetJustification(ETextJustify::Left);
		{
			FSlateFontInfo RowFont = RowLabel->GetFont();
			RowFont.Size = 20;
			RowFont.FontObject = MyBondageLifeUI::LoadUIFont();
			RowLabel->SetFont(RowFont);
		}
		RowButton->AddChild(RowLabel);

		if (UScrollBoxSlot* RowSlot = Cast<UScrollBoxSlot>(RoomListBox->AddChild(RowButton)))
		{
			RowSlot->SetPadding(FMargin(0.0f, 4.0f));
		}
	}
}

void UMainSceneWidget::JoinLocalRoomByIndex(int32 RoomIndex)
{
	if (!DisplayedLocalRooms.IsValidIndex(RoomIndex))
	{
		return;
	}

	const FMyBondageLifeRoomInfo Room = DisplayedLocalRooms[RoomIndex];
	CloseRoomBrowser();

	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeSessionSubsystem* Session = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>()
		: nullptr;

	if (!Session)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("MainScene: session subsystem unavailable."));
		return;
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("MainScene: joining local room '%s' at %s."), *Room.RoomName, *Room.GetEndpoint());

	Session->JoinRoom(Room);
}

void UMainSceneWidget::HandleCreateLocalRoomClicked()
{
	OpenRoomInfoPanel(true);
}

void UMainSceneWidget::HandleJoinLocalRoomClicked()
{
	OpenLocalRoomBrowser();
}



// ---------------------------------------------------------------------------
// 房间信息面板
// ---------------------------------------------------------------------------
namespace
{
	FString TrimField(const FString& In) { return In.TrimStartAndEnd(); }

	bool IsDigitsOnly(const FString& In)
	{
		if (In.IsEmpty()) { return false; }
		for (const TCHAR Ch : In)
		{
			if (Ch < '0' || Ch > '9') { return false; }
		}
		return true;
	}

	// 返回规范化后的列表（去空格）；格式非法返回 false。
	bool NormalizeUidList(const FString& In, FString& Out)
	{
	// 只允许数字与英文逗号；忽略空白/换行（多行输入）；连续逗号或其它字符判为非法。
	Out.Reset();
	bool bExpectDigit = true;
	bool bAny = false;
	for (const TCHAR Ch : In)
	{
		if (Ch == TEXT(' ') || Ch == TEXT('\t') || Ch == TEXT('\r') || Ch == TEXT('\n')) { continue; }
		if (Ch == TEXT(','))
		{
			if (bExpectDigit) { return false; }
			Out += TEXT(",");
			bExpectDigit = true;
			continue;
		}
		if (Ch < '0' || Ch > '9') { return false; }
		Out += Ch;
		bExpectDigit = false;
		bAny = true;
	}
	if (!bAny) { return true; }
	if (bExpectDigit) { return false; }
	return true;
	}
}

void UMainSceneWidget::ShowRoomInfoError(const FString& Message)
{
	UE_LOG(LogMyBondageLife, Warning, TEXT("RoomInfo: %s"), *Message);
	if (RoomInfoWidget && RoomInfoWidget->IsVisible())
	{
		if (auto* Box = Cast<UEditableTextBox>(FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_Input_RoomName"))))
		{
			Box->SetError(FText::FromString(Message));
		}
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Red, FString::Printf(TEXT("[房间信息] %s"), *Message));
	}
}


void UMainSceneWidget::HandleVisitModeAll(bool bChecked)
{
	if (!bChecked || !RoomInfoWidget || !RoomInfoWidget->WidgetTree) { return; }
	if (UCheckBox* Admin = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_OnlyAdmin")))) { Admin->SetIsChecked(false); }
	if (UCheckBox* White = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_OnlyAdminWhitelist")))) { White->SetIsChecked(false); }
}

void UMainSceneWidget::HandleVisitModeAdmin(bool bChecked)
{
	if (!bChecked || !RoomInfoWidget || !RoomInfoWidget->WidgetTree) { return; }
	if (UCheckBox* All = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_All")))) { All->SetIsChecked(false); }
	if (UCheckBox* White = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_OnlyAdminWhitelist")))) { White->SetIsChecked(false); }
}

void UMainSceneWidget::HandleVisitModeWhitelist(bool bChecked)
{
	if (!bChecked || !RoomInfoWidget || !RoomInfoWidget->WidgetTree) { return; }
	if (UCheckBox* All = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_All")))) { All->SetIsChecked(false); }
	if (UCheckBox* Admin = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_OnlyAdmin")))) { Admin->SetIsChecked(false); }
}

void UMainSceneWidget::BindVisitModeCheckboxes()
{
	if (!RoomInfoWidget || !RoomInfoWidget->WidgetTree) { return; }
	if (UCheckBox* All = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_All"))))
	{
		All->OnCheckStateChanged.AddUniqueDynamic(this, &UMainSceneWidget::HandleVisitModeAll);
	}
	if (UCheckBox* Admin = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_OnlyAdmin"))))
	{
		Admin->OnCheckStateChanged.AddUniqueDynamic(this, &UMainSceneWidget::HandleVisitModeAdmin);
	}
	if (UCheckBox* White = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_OnlyAdminWhitelist"))))
	{
		White->OnCheckStateChanged.AddUniqueDynamic(this, &UMainSceneWidget::HandleVisitModeWhitelist);
	}
}

void UMyBondageLifeMapAction::HandleClicked()
{
	if (UMainSceneWidget* Widget = Owner.Get())
	{
		Widget->SelectRoomMap(MapName);
	}
}

void UMainSceneWidget::SetRoomInfoMode(bool bEditing)
{
	bEditingHostedRoom = bEditing;
	UWidgetTree* Tree = RoomInfoWidget->WidgetTree;
	if (UWidget* Panel = FindWidgetDeep(Tree, TEXT("W_Panel_Map")))
	{
		Panel->SetVisibility(bEditing ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
	if (UTextBlock* Label = Cast<UTextBlock>(FindWidgetDeep(Tree, TEXT("W_Confirm_Label"))))
	{
		Label->SetText(bEditing
			? NSLOCTEXT("RoomInfo", "UpdateRoom", "更新房间")
			: NSLOCTEXT("RoomInfo", "CreateRoom", "创建房间"));
	}
}

void UMainSceneWidget::BuildRoomMapList()
{
	SelectedRoomMap = UMyBondageLifeSessionSubsystem::DefaultRoomMapName();
	bRoomMapPickedByPlayer = false;
	RoomMapActions.Reset();

	UScrollBox* List = Cast<UScrollBox>(FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_MapScrollBox")));
	const UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/DataTable/DT_MapList.DT_MapList"));
	UClass* BlockClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_MapBlock.WBP_MapBlock_C"));
	if (!List || !Table || !Table->GetRowStruct() || !BlockClass)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("RoomInfo: map list assets or widgets are missing"));
		return;
	}

	// The table uses ST_MapList, a Blueprint struct whose internal field names include GUIDs.
	const FStrProperty* MapField = nullptr;
	const FObjectPropertyBase* IconField = nullptr;
	const FTextProperty* IntroField = nullptr;
	for (TFieldIterator<FProperty> Field(Table->GetRowStruct()); Field; ++Field)
	{
		const FString Name = DataTableUtils::GetPropertyExportName(*Field);
		if (Name == TEXT("MapName")) { MapField = CastField<FStrProperty>(*Field); }
		if (Name == TEXT("Icon")) { IconField = CastField<FObjectPropertyBase>(*Field); }
		if (Name == TEXT("IntroName")) { IntroField = CastField<FTextProperty>(*Field); }
	}

	List->ClearChildren();
	if (!MapField || !IconField || !IntroField)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("RoomInfo: DT_MapList must define MapName, Icon and IntroName"));
		return;
	}

	TSet<FString> AddedMaps;
	for (const FName RowName : Table->GetRowNames())
	{
		const uint8* Row = Table->FindRowUnchecked(RowName);
		const FString MapName = MapField->GetPropertyValue_InContainer(Row);
		if (AddedMaps.Contains(MapName) || UMyBondageLifeSessionSubsystem::FindRoomMapPackage(MapName).IsEmpty())
		{
			continue;
		}

		UUserWidget* Block = CreateWidget<UUserWidget>(this, BlockClass);
		if (!Block)
		{
			continue;
		}
		UButton* Button = Cast<UButton>(FindWidgetDeep(Block->WidgetTree, TEXT("W_BtnImg")));
		if (!Button)
		{
			continue;
		}
		if (UTextBlock* Label = Cast<UTextBlock>(FindWidgetDeep(Block->WidgetTree, TEXT("W_Name"))))
		{
			Label->SetText(IntroField->GetPropertyValue_InContainer(Row));
		}
		if (UTexture2D* Icon = Cast<UTexture2D>(IconField->GetObjectPropertyValue_InContainer(Row)))
		{
			if (UImage* Image = Cast<UImage>(Button->GetContent()))
			{
				FSlateBrush Brush = Image->GetBrush();
				Brush.SetResourceObject(Icon);
				Image->SetBrush(Brush);
			}
			else
			{
				FButtonStyle Style = Button->GetStyle();
				for (FSlateBrush* Brush : {&Style.Normal, &Style.Hovered, &Style.Pressed, &Style.Disabled})
				{
					Brush->SetResourceObject(Icon);
				}
				Button->SetStyle(Style);
			}
		}

		UMyBondageLifeMapAction* Action = NewObject<UMyBondageLifeMapAction>(this);
		Action->Owner = this;
		Action->Button = Button;
		Action->MapName = MapName;
		Button->OnClicked.AddDynamic(Action, &UMyBondageLifeMapAction::HandleClicked);
		RoomMapActions.Add(Action);
		List->AddChild(Block);
		AddedMaps.Add(MapName);
	}
	if (RoomMapActions.Num() && !AddedMaps.Contains(SelectedRoomMap))
	{
		SelectedRoomMap = RoomMapActions[0]->MapName;
	}
	RefreshRoomMapButtons();
}

void UMainSceneWidget::RefreshRoomMapButtons()
{
	for (const UMyBondageLifeMapAction* Action : RoomMapActions)
	{
		if (UButton* Button = Action->Button.Get())
		{
			Button->SetIsEnabled(Action->MapName != SelectedRoomMap);
		}
	}
}

void UMainSceneWidget::SelectRoomMap(const FString& MapName)
{
	if (!bEditingHostedRoom && RoomInfoWidget && RoomInfoWidget->IsVisible())
	{
		SelectedRoomMap = MapName;
		bRoomMapPickedByPlayer = true;
		RefreshRoomMapButtons();
	}
}

void UMainSceneWidget::HandleRoomDetailsForInfo(const FMyBondageLifeServerRoom& Room)
{
	FillRoomInfoFromRoom(Room);
	if (bConfirmEosOnCreate)
	{
		bEosSavedPassword = Room.bHasPassword;
	}
	if (!bRoomMapPickedByPlayer && RoomMapActions.ContainsByPredicate(
		[&Room](const UMyBondageLifeMapAction* Action) { return Action->MapName == Room.MapName; }))
	{
		SelectedRoomMap = Room.MapName;
		RefreshRoomMapButtons();
	}
}

void UMainSceneWidget::RequestRoomInfoSettings()
{
	auto* Rooms = GetRoomService();
	if (!Rooms)
	{
		ShowRoomInfoError(TEXT("房间服务不可用，请关闭面板后重试"));
		return;
	}
	Rooms->FetchMyRoomSettings(
		[WeakThis = TWeakObjectPtr(this), Serial = RoomInfoRequestSerial](const FText& Error, const FMyBondageLifeServerRoom* Room)
		{
			auto* Self = WeakThis.Get();
			if (!Self || Self->RoomInfoRequestSerial != Serial || !Self->RoomInfoWidget || !Self->RoomInfoWidget->IsVisible())
			{
				return;
			}
			if (!Error.IsEmpty() && !Self->bPendingLocalRoom)
			{
				Self->ShowRoomInfoError(FString::Printf(TEXT("读取房间设置失败，请关闭面板后重试（%s）"), *Error.ToString()));
				return;
			}
			if (Room)
			{
				Self->HandleRoomDetailsForInfo(*Room);
			}
			Self->SetRoomInfoReady(true);
		});
}

void UMainSceneWidget::FillRoomInfoFromRoom(const FMyBondageLifeServerRoom& Room)
{
	if (!RoomInfoWidget || !RoomInfoWidget->WidgetTree) { return; }
	auto SetText = [this](const TCHAR* Name, const FString& Value)
	{
		if (UWidget* Box = FindWidgetDeep(RoomInfoWidget->WidgetTree, Name))
		{
			SetInputText(Box, Value);
		}
	};

	SetText(TEXT("W_Room_Input_RoomName"), Room.RoomName);
	SetText(TEXT("W_Room_Input_RoomDesc"), Room.Description);
	SetText(TEXT("W_Room_Input_RoomMaxPlayerNum"), FString::FromInt(Room.MaxPlayers));
	SetText(TEXT("W_Room_RoomAdminInput"), FString::Join(Room.Admins, TEXT(",")));
	SetText(TEXT("W_Room_RoomWhitelistInput"), FString::Join(Room.Whitelist, TEXT(",")));
	SetText(TEXT("W_Room_RoomBlacklistInput"), FString::Join(Room.Blacklist, TEXT(",")));

	if (UComboBoxString* LanguageBox = Cast<UComboBoxString>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_RoomLanguageComboBox"))))
	{
		FString Label = TEXT("中文");
		if (Room.Language == TEXT("en")) { Label = TEXT("English"); }
		else if (Room.Language == TEXT("ko")) { Label = TEXT("한국어"); }
		else if (Room.Language == TEXT("ja")) { Label = TEXT("日本語"); }
		if (LanguageBox->GetOptionCount() == 0)
		{
			LanguageBox->AddOption(TEXT("中文"));
			LanguageBox->AddOption(TEXT("English"));
			LanguageBox->AddOption(TEXT("한국어"));
			LanguageBox->AddOption(TEXT("日本語"));
		}
		LanguageBox->SetSelectedOption(Label);
	}

	UCheckBox* AllBox = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_All")));
	UCheckBox* AdminBox = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_OnlyAdmin")));
	UCheckBox* WhiteBox = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_OnlyAdminWhitelist")));
	if (AllBox) { AllBox->SetIsChecked(Room.VisitMode == TEXT("all")); }
	if (AdminBox) { AdminBox->SetIsChecked(Room.VisitMode == TEXT("admin")); }
	if (WhiteBox) { WhiteBox->SetIsChecked(Room.VisitMode == TEXT("admin_whitelist")); }
}


namespace
{
	FString SanitizeUidText(const FString& In)
	{
		FString Out;
		bool bLastSep = false;
		for (const TCHAR Ch : In)
		{
			if (Ch >= 48 && Ch <= 57)
			{
				Out += Ch;
				bLastSep = false;
			}
			else if (Ch == 44 || Ch == 10 || Ch == 13)
			{
				if (!bLastSep && !Out.IsEmpty())
				{
					Out += (Ch == 44) ? TEXT(",") : TEXT("\n");
					bLastSep = true;
				}
			}
		}
		return Out;
	}
}

void UMainSceneWidget::BindUidInputFilters()
{
	if (!RoomInfoWidget || !RoomInfoWidget->WidgetTree) { return; }
	if (UEditableTextBox* Box = Cast<UEditableTextBox>(FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_RoomAdminInput")))) { Box->OnTextChanged.AddUniqueDynamic(this, &UMainSceneWidget::HandleAdminInputChanged); }
	else if (UMultiLineEditableTextBox* MBox = Cast<UMultiLineEditableTextBox>(FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_RoomAdminInput")))) { MBox->OnTextChanged.AddUniqueDynamic(this, &UMainSceneWidget::HandleAdminInputChanged); }
	if (UEditableTextBox* Box = Cast<UEditableTextBox>(FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_RoomWhitelistInput")))) { Box->OnTextChanged.AddUniqueDynamic(this, &UMainSceneWidget::HandleWhitelistInputChanged); }
	else if (UMultiLineEditableTextBox* MBox = Cast<UMultiLineEditableTextBox>(FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_RoomWhitelistInput")))) { MBox->OnTextChanged.AddUniqueDynamic(this, &UMainSceneWidget::HandleWhitelistInputChanged); }
	if (UEditableTextBox* Box = Cast<UEditableTextBox>(FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_RoomBlacklistInput")))) { Box->OnTextChanged.AddUniqueDynamic(this, &UMainSceneWidget::HandleBlacklistInputChanged); }
	else if (UMultiLineEditableTextBox* MBox = Cast<UMultiLineEditableTextBox>(FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_RoomBlacklistInput")))) { MBox->OnTextChanged.AddUniqueDynamic(this, &UMainSceneWidget::HandleBlacklistInputChanged); }
}

struct UMainSceneWidget::FRoomUidQuickAddRequest
{
	TArray<FString> Accounts;
	TArray<FString> Uids;
	uint32 Serial = 0;
	int32 NextAccount = 0;
	int32 InFlight = 0;
	bool bWhitelist = false;
	bool bResolving = false;
};

void UMainSceneWidget::BindRoomUidQuickAddButtons()
{
	const TPair<const TCHAR*, FName> Bindings[] = {
		{ TEXT("W_RoomAdmin_QuickAdd_Friend"), GET_FUNCTION_NAME_CHECKED(ThisClass, HandleQuickAddAdminFriends) },
		{ TEXT("W_RoomAdmin_QuickAdd_Lover"), GET_FUNCTION_NAME_CHECKED(ThisClass, HandleQuickAddAdminLovers) },
		{ TEXT("W_RoomAdmin_QuickAdd_Master"), GET_FUNCTION_NAME_CHECKED(ThisClass, HandleQuickAddAdminContracts) },
		{ TEXT("W_WhiteList_QuickAdd_Friend"), GET_FUNCTION_NAME_CHECKED(ThisClass, HandleQuickAddWhitelistFriends) },
		{ TEXT("W_WhiteList_QuickAdd_Lover"), GET_FUNCTION_NAME_CHECKED(ThisClass, HandleQuickAddWhitelistLovers) },
		{ TEXT("W_WhiteList_QuickAdd_Master"), GET_FUNCTION_NAME_CHECKED(ThisClass, HandleQuickAddWhitelistContracts) },
	};
	RoomUidQuickAddButtons.Reset();
	for (const auto& Binding : Bindings)
	{
		if (auto* Button = Cast<UButton>(FindWidgetDeep(RoomInfoWidget->WidgetTree, Binding.Key)))
		{
			FScriptDelegate Handler;
			Handler.BindUFunction(this, Binding.Value);
			Button->OnClicked.AddUnique(Handler);
			RoomUidQuickAddButtons.Add(Button);
		}
	}
}

void UMainSceneWidget::HandleQuickAddAdminFriends() { QuickAddRoomUids(false, ERoomUidRelation::Friend); }
void UMainSceneWidget::HandleQuickAddAdminLovers() { QuickAddRoomUids(false, ERoomUidRelation::Lover); }
void UMainSceneWidget::HandleQuickAddAdminContracts() { QuickAddRoomUids(false, ERoomUidRelation::Master); }
void UMainSceneWidget::HandleQuickAddWhitelistFriends() { QuickAddRoomUids(true, ERoomUidRelation::Friend); }
void UMainSceneWidget::HandleQuickAddWhitelistLovers() { QuickAddRoomUids(true, ERoomUidRelation::Lover); }
void UMainSceneWidget::HandleQuickAddWhitelistContracts() { QuickAddRoomUids(true, ERoomUidRelation::Master); }

bool UMainSceneWidget::IsRoomQuickAddCurrent(uint32 Serial) const
{
	return RoomInfoRequestSerial == Serial && RoomInfoWidget && RoomInfoWidget->IsVisible();
}

void UMainSceneWidget::QuickAddRoomUids(bool bWhitelist, ERoomUidRelation Relation)
{
	if (!bRoomInfoReady || bRoomInfoUpdatePending || bRoomUidQuickAddPending || !IsRoomQuickAddCurrent(RoomInfoRequestSerial))
	{
		return;
	}
	auto* Account = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account || !Account->IsLoggedIn())
	{
		ShowRoomInfoError(TEXT("请先登录再快速添加名单"));
		return;
	}

	bRoomUidQuickAddPending = true;
	SetRoomInfoReady(true);
	const auto Request = MakeShared<FRoomUidQuickAddRequest>();
	Request->Serial = RoomInfoRequestSerial;
	Request->bWhitelist = bWhitelist;
	Account->FetchFriends([WeakThis = TWeakObjectPtr(this), WeakAccount = TWeakObjectPtr(Account), Request, Relation](bool bLoaded)
	{
		auto* Self = WeakThis.Get();
		auto* AccountSubsystem = WeakAccount.Get();
		if (!Self || !AccountSubsystem || !Self->IsRoomQuickAddCurrent(Request->Serial))
		{
			return;
		}
		if (!bLoaded)
		{
			Self->bRoomUidQuickAddPending = false;
			Self->SetRoomInfoReady(true);
			Self->ShowRoomInfoError(TEXT("读取关系名单失败，请重试"));
			return;
		}

		for (const FMyBondageLifeFriendEntry& Friend : AccountSubsystem->GetFriends())
		{
			const bool bMatches = Relation == ERoomUidRelation::Friend
				|| (Relation == ERoomUidRelation::Lover && (Friend.RomanceStage == TEXT("lover") || Friend.RomanceStage == TEXT("married")))
				|| (Relation == ERoomUidRelation::Master && Friend.ContractRole != EMyBondageLifeContractRole::None);
			if (bMatches)
			{
				Request->Accounts.Add(Friend.AccountName);
			}
		}
		Request->Uids.SetNum(Request->Accounts.Num());
		Self->ResolveRoomQuickAddUids(*AccountSubsystem, Request);
	});
}

void UMainSceneWidget::ResolveRoomQuickAddUids(UMyBondageLifeAccountSubsystem& Account, const TSharedRef<FRoomUidQuickAddRequest>& Request)
{
	if (Request->bResolving || !IsRoomQuickAddCurrent(Request->Serial))
	{
		return;
	}
	// A fresh cache hit may complete inline. Only the outer call advances the queue in that case.
	TGuardValue<bool> Resolving(Request->bResolving, true);
	while (Request->InFlight < 4 && Request->NextAccount < Request->Accounts.Num())
	{
		const int32 Index = Request->NextAccount++;
		const FString& Name = Request->Accounts[Index];
		FMyBondageLifeUserProfile Cached;
		if (Account.GetUserProfile(Name, Cached) && IsDigitsOnly(Cached.Uid))
		{
			Request->Uids[Index] = MoveTemp(Cached.Uid);
			continue;
		}

		++Request->InFlight;
		Account.FetchUserProfile(Name,
			[WeakThis = TWeakObjectPtr(this), WeakAccount = TWeakObjectPtr(&Account), Request, Index](const FMyBondageLifeUserProfile* Profile)
			{
				if (Profile && IsDigitsOnly(Profile->Uid))
				{
					Request->Uids[Index] = Profile->Uid;
				}
				--Request->InFlight;
				if (auto* Self = WeakThis.Get())
				{
					if (auto* AccountSubsystem = WeakAccount.Get())
					{
						Self->ResolveRoomQuickAddUids(*AccountSubsystem, Request);
					}
				}
			});
	}
	if (Request->InFlight == 0)
	{
		FinishRoomQuickAdd(*Request);
	}
}

void UMainSceneWidget::FinishRoomQuickAdd(const FRoomUidQuickAddRequest& Request)
{
	bRoomUidQuickAddPending = false;
	SetRoomInfoReady(true);
	if (Request.Uids.ContainsByPredicate([](const FString& Uid) { return Uid.IsEmpty(); }))
	{
		ShowRoomInfoError(TEXT("部分 UID 获取失败，请重试"));
		return;
	}
	if (Request.Uids.IsEmpty())
	{
		return;
	}

	UWidget* Input = FindWidgetDeep(RoomInfoWidget->WidgetTree,
		Request.bWhitelist ? TEXT("W_Room_RoomWhitelistInput") : TEXT("W_Room_RoomAdminInput"));
	FString Current = ReadInputText(Input);
	Current.ReplaceInline(TEXT("\r"), TEXT(","));
	Current.ReplaceInline(TEXT("\n"), TEXT(","));
	TArray<FString> Existing;
	Current.ParseIntoArray(Existing, TEXT(","), true);

	TArray<FString> Merged;
	TSet<FString> Seen;
	for (FString& Entry : Existing)
	{
		Entry.TrimStartAndEndInline();
		if (!Entry.IsEmpty() && !Seen.Contains(Entry))
		{
			Seen.Add(Entry);
			Merged.Add(Entry);
		}
	}
	// The room API caps each list at 50 entries.
	constexpr int32 MaxRoomListEntries = 50;
	int32 Skipped = 0;
	for (const FString& Uid : Request.Uids)
	{
		if (Seen.Contains(Uid)) { continue; }
		Seen.Add(Uid);
		if (Merged.Num() < MaxRoomListEntries) { Merged.Add(Uid); }
		else { ++Skipped; }
	}
	SetInputText(Input, FString::Join(Merged, TEXT(",")));
	if (Skipped > 0)
	{
		ShowRoomInfoError(FString::Printf(TEXT("名单最多可保存 50 位玩家，另有 %d 位未添加"), Skipped));
	}
}

void UMainSceneWidget::HandleAdminInputChanged(const FText& Text)
{
	{
		const FString Clean = SanitizeUidText(Text.ToString());
		UE_LOG(LogMyBondageLife, Log, TEXT("RoomInfo: uid input %s -> %s"), *Text.ToString(), *Clean);
		if (Clean != Text.ToString() && RoomInfoWidget && RoomInfoWidget->WidgetTree) { SetInputText(FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_RoomAdminInput")), Clean); }
	}
}

void UMainSceneWidget::HandleWhitelistInputChanged(const FText& Text)
{
	if (UEditableTextBox* Box = RoomInfoWidget && RoomInfoWidget->WidgetTree ? Cast<UEditableTextBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_RoomWhitelistInput"))) : nullptr)
	{
		const FString Clean = SanitizeUidText(Text.ToString());
		UE_LOG(LogMyBondageLife, Log, TEXT("RoomInfo: uid input %s -> %s"), *Text.ToString(), *Clean);
		if (Clean != Text.ToString()) { Box->SetText(FText::FromString(Clean)); }
	}
}

void UMainSceneWidget::HandleBlacklistInputChanged(const FText& Text)
{
	if (UEditableTextBox* Box = RoomInfoWidget && RoomInfoWidget->WidgetTree ? Cast<UEditableTextBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_RoomBlacklistInput"))) : nullptr)
	{
		const FString Clean = SanitizeUidText(Text.ToString());
		UE_LOG(LogMyBondageLife, Log, TEXT("RoomInfo: uid input %s -> %s"), *Text.ToString(), *Clean);
		if (Clean != Text.ToString()) { Box->SetText(FText::FromString(Clean)); }
	}
}
void UMainSceneWidget::FillRoomInfoDefaults()
{
	if (!RoomInfoWidget || !RoomInfoWidget->WidgetTree) { return; }
	auto SetText = [this](const TCHAR* Name, const FString& Value)
	{
		if (UWidget* Box = FindWidgetDeep(RoomInfoWidget->WidgetTree, Name))
		{
			SetInputText(Box, Value);
		}
	};

	// 房间信息只从服务端读取（FetchMyRoomSettings）；
	// 服务端没有记录时使用当前账号的默认信息，不读本地缓存或上一个账号的会话数据。
	FMyBondageLifeRoomSettings Settings;
	FString PlayerName = TEXT("玩家");
	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		const FString CharacterName = Account->GetCharacterName();
		PlayerName = CharacterName.IsEmpty() ? Account->GetAccountName() : CharacterName;
	}
	Settings.Name = PlayerName + TEXT("的房间");
	Settings.MaxPlayers = 8;
	Settings.Language = TEXT("zh");
	Settings.VisitMode = 0;

	SetText(TEXT("W_Room_Input_RoomName"), Settings.Name);
	SetText(TEXT("W_Room_Input_RoomDesc"), Settings.Description);
	SetText(TEXT("W_Room_Input_RoomSecretWord"), Settings.Password);
	SetText(TEXT("W_Room_Input_RoomMaxPlayerNum"), FString::FromInt(Settings.MaxPlayers));
	SetText(TEXT("W_Room_RoomAdminInput"), Settings.Admins);
	SetText(TEXT("W_Room_RoomWhitelistInput"), Settings.Whitelist);
	SetText(TEXT("W_Room_RoomBlacklistInput"), Settings.Blacklist);

	if (UComboBoxString* LanguageBox = Cast<UComboBoxString>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_RoomLanguageComboBox"))))
	{
		if (LanguageBox->GetOptionCount() == 0)
		{
			LanguageBox->AddOption(TEXT("中文"));
			LanguageBox->AddOption(TEXT("English"));
			LanguageBox->AddOption(TEXT("한국어"));
			LanguageBox->AddOption(TEXT("日本語"));
		}
		FString Label = TEXT("中文");
		if (Settings.Language == TEXT("en")) { Label = TEXT("English"); }
		else if (Settings.Language == TEXT("ko")) { Label = TEXT("한국어"); }
		else if (Settings.Language == TEXT("ja")) { Label = TEXT("日本語"); }
		LanguageBox->SetSelectedOption(Label);
	}

	UCheckBox* AllBox = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_All")));
	UCheckBox* AdminBox = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_OnlyAdmin")));
	UCheckBox* WhiteBox = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_OnlyAdminWhitelist")));
	if (AllBox) { AllBox->SetIsChecked(Settings.VisitMode == 0); }
	if (AdminBox) { AdminBox->SetIsChecked(Settings.VisitMode == 1); }
	if (WhiteBox) { WhiteBox->SetIsChecked(Settings.VisitMode == 2); }
}

bool UMainSceneWidget::ReadRoomInfoSettings(FMyBondageLifeRoomSettings& OutSettings, FString& OutError)
{
	if (!RoomInfoWidget || !RoomInfoWidget->WidgetTree) { OutError = TEXT("面板不可用"); return false; }

	auto GetText = [this](const TCHAR* Name) -> FString
	{
		if (UWidget* Box = FindWidgetDeep(RoomInfoWidget->WidgetTree, Name))
		{
			return TrimField(ReadInputText(Box));
		}
		return FString();
	};

	OutSettings.Name = GetText(TEXT("W_Room_Input_RoomName"));
	if (OutSettings.Name.IsEmpty()) { OutError = TEXT("房间名不能为空"); return false; }
	if (OutSettings.Name.Len() > 10) { OutError = TEXT("房间名不能超过 10 个字符"); return false; }

	OutSettings.Description = GetText(TEXT("W_Room_Input_RoomDesc"));
	if (OutSettings.Description.Len() > 40) { OutError = TEXT("房间描述不能超过 40 个字符"); return false; }

	OutSettings.Password = GetText(TEXT("W_Room_Input_RoomSecretWord"));
	if ((bEditingHostedRoom || bConfirmEosOnCreate || !DedicatedSettingsRoomId.IsEmpty()) && OutSettings.Password == TEXT("清除"))
	{
		OutSettings.Password.Reset();
	}
	if (!OutSettings.Password.IsEmpty())
	{
		if (!IsDigitsOnly(OutSettings.Password) || OutSettings.Password.Len() > 8)
		{
			OutError = TEXT("密码只能是数字且不超过 8 位");
			return false;
		}
	}

	const FString MaxText = GetText(TEXT("W_Room_Input_RoomMaxPlayerNum"));
	if (!IsDigitsOnly(MaxText)) { OutError = TEXT("人数上限必须是数字"); return false; }
	OutSettings.MaxPlayers = FCString::Atoi(*MaxText);
	if (OutSettings.MaxPlayers < 1 || OutSettings.MaxPlayers > 10)
	{
		OutError = TEXT("人数上限需在 1~10 之间");
		return false;
	}

	if (!NormalizeUidList(GetText(TEXT("W_Room_RoomAdminInput")), OutSettings.Admins))
	{
		OutError = TEXT("管理员列表格式错误（数字+英文逗号）");
		return false;
	}
	if (!NormalizeUidList(GetText(TEXT("W_Room_RoomWhitelistInput")), OutSettings.Whitelist))
	{
		OutError = TEXT("白名单格式错误（数字+英文逗号）");
		return false;
	}
	if (!NormalizeUidList(GetText(TEXT("W_Room_RoomBlacklistInput")), OutSettings.Blacklist))
	{
		OutError = TEXT("黑名单格式错误（数字+英文逗号）");
		return false;
	}

	if (UComboBoxString* LanguageBox = Cast<UComboBoxString>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_RoomLanguageComboBox"))))
	{
		const FString Selected = LanguageBox->GetSelectedOption();
		if (Selected == TEXT("English")) { OutSettings.Language = TEXT("en"); }
		else if (Selected == TEXT("한국어")) { OutSettings.Language = TEXT("ko"); }
		else if (Selected == TEXT("日本語")) { OutSettings.Language = TEXT("ja"); }
		else { OutSettings.Language = TEXT("zh"); }
	}

	UCheckBox* AllBox = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_All")));
	UCheckBox* AdminBox = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_OnlyAdmin")));
	UCheckBox* WhiteBox = Cast<UCheckBox>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Room_VisitMode_ModeCheck_OnlyAdminWhitelist")));

	// 互斥：以最后勾选的一项为准（优先级 白名单 > 管理员 > 所有人）。
	const bool bAll = AllBox && AllBox->IsChecked();
	const bool bAdmin = AdminBox && AdminBox->IsChecked();
	const bool bWhite = WhiteBox && WhiteBox->IsChecked();

	if (bWhite) { OutSettings.VisitMode = 2; }
	else if (bAdmin) { OutSettings.VisitMode = 1; }
	else { OutSettings.VisitMode = 0; }

	// 回写互斥状态，保证界面上始终只有一个勾选。
	if (AllBox) { AllBox->SetIsChecked(OutSettings.VisitMode == 0); }
	if (AdminBox) { AdminBox->SetIsChecked(OutSettings.VisitMode == 1); }
	if (WhiteBox) { WhiteBox->SetIsChecked(OutSettings.VisitMode == 2); }

	return true;
}
bool UMainSceneWidget::EnsureRoomInfoPanel(int32 ZOrder)
{
	if (!RoomInfoWidget)
	{
		UClass* PanelClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_RoomInfo.WBP_RoomInfo_C"));
		if (!PanelClass)
		{
			UE_LOG(LogMyBondageLife, Warning, TEXT("RoomInfo: WBP_RoomInfo not found"));
			return false;
		}
		RoomInfoWidget = CreateWidget<UUserWidget>(this, PanelClass);
		if (!RoomInfoWidget) { return false; }
		if (UButton* CloseBtn = Cast<UButton>(RoomInfoWidget->WidgetTree->FindWidget(TEXT("W_Close"))))
		{
			CloseBtn->OnClicked.AddUniqueDynamic(this, &UMainSceneWidget::HandleRoomInfoCloseClicked);
		}
		if (UButton* ConfirmBtn = Cast<UButton>(FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Confirm"))))
		{
			ConfirmBtn->OnClicked.AddUniqueDynamic(this, &UMainSceneWidget::HandleRoomInfoConfirmClicked);
		}
	}

	++RoomInfoRequestSerial;
	bRoomUidQuickAddPending = false;
	BindRoomUidQuickAddButtons();
	SetRoomInfoReady(false);
	if (auto* Box = Cast<UEditableTextBox>(FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_Input_RoomName"))))
	{
		Box->SetError(FText::GetEmpty());
	}
	if (!RoomInfoWidget->IsInViewport())
	{
		RoomInfoWidget->AddToViewport(ZOrder);
	}
	RoomInfoWidget->SetVisibility(ESlateVisibility::Visible);
	BindVisitModeCheckboxes();
	BindUidInputFilters();
	return true;
}

void UMainSceneWidget::SetRoomInfoReady(bool bReady)
{
	bRoomInfoReady = bReady;
	if (RoomInfoWidget)
	{
		if (auto* ConfirmButton = Cast<UButton>(FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Confirm"))))
		{
			ConfirmButton->SetIsEnabled(bReady && !bRoomUidQuickAddPending);
		}
	}
	for (const TWeakObjectPtr<UButton>& Button : RoomUidQuickAddButtons)
	{
		if (Button.IsValid())
		{
			Button->SetIsEnabled(bReady && !bRoomUidQuickAddPending);
		}
	}
}

bool UMainSceneWidget::OpenHostedRoomInfo(TFunction<void()> OnClosed)
{
	const auto* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr;
	if (!Session || (!Session->IsHosting() && !Session->IsDedicatedRoomOwner()) || !Session->IsInSession() || !EnsureRoomInfoPanel(160))
	{
		return false;
	}

	SetRoomInfoMode(true);
	OnHostedRoomInfoClosed = MoveTemp(OnClosed);
	bPendingLocalRoom = false;
	if (Session->IsDedicatedRoomOwner())
	{
		DedicatedSettingsRoomId = Session->GetCurrentRoomId();
		bDedicatedSettingsMapLocked = true;
		FillRoomInfoDefaults();
		RequestRoomInfoSettings();
		return true;
	}
	const FMyBondageLifeRoomSettings& Settings = Session->GetRoomSettings();
	FMyBondageLifeServerRoom Room;
	Room.RoomName = Session->GetRoomName();
	Room.Description = Settings.Description;
	Room.MaxPlayers = Session->GetMaxPlayers();
	Room.Language = Settings.Language;
	Room.VisitMode = Settings.VisitMode == 2 ? TEXT("admin_whitelist") : Settings.VisitMode == 1 ? TEXT("admin") : TEXT("all");
	Settings.Admins.ParseIntoArray(Room.Admins, TEXT(","), true);
	Settings.Whitelist.ParseIntoArray(Room.Whitelist, TEXT(","), true);
	Settings.Blacklist.ParseIntoArray(Room.Blacklist, TEXT(","), true);
	FillRoomInfoFromRoom(Room);
	UWidget* PasswordInput = FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_Input_RoomSecretWord"));
	SetInputText(PasswordInput, FString());
	const FText Hint = FText::FromString(TEXT("留空保留，输入“清除”取消密码"));
	if (auto* Box = Cast<UEditableTextBox>(PasswordInput))
	{
		Box->SetHintText(Hint);
	}
	else if (auto* MultiLine = Cast<UMultiLineEditableTextBox>(PasswordInput))
	{
		MultiLine->SetHintText(Hint);
	}
	if (Session->IsHostingEOS())
	{
		RequestRoomInfoSettings();
	}
	else
	{
		SetRoomInfoReady(true);
	}
	return true;
}

bool UMainSceneWidget::CloseHostedRoomInfo()
{
	if (!bEditingHostedRoom || !RoomInfoWidget || !RoomInfoWidget->IsVisible())
	{
		return false;
	}
	if (!bRoomInfoUpdatePending)
	{
		RoomInfoWidget->SetVisibility(ESlateVisibility::Collapsed);
		if (OnHostedRoomInfoClosed)
		{
			auto Callback = MoveTemp(OnHostedRoomInfoClosed);
			Callback();
		}
	}
	return true;
}

void UMainSceneWidget::RemoveHostedRoomInfo()
{
	if (RoomInfoWidget && bEditingHostedRoom)
	{
		RoomInfoWidget->RemoveFromParent();
		RoomInfoWidget = nullptr;
		OnHostedRoomInfoClosed = {};
	}
}

void UMainSceneWidget::OpenRoomInfoPanel(bool bLocal, const FString& InDedicatedSettingsRoomId)
{
	bPendingLocalRoom = bLocal;
	DedicatedSettingsRoomId = InDedicatedSettingsRoomId;
	bEosSavedPassword = false;
	if (!EnsureRoomInfoPanel(60))
	{
		return;
	}
	SetRoomInfoMode(false);
	BuildRoomMapList();
	FillRoomInfoDefaults();

	RequestRoomInfoSettings();
	UE_LOG(LogMyBondageLife, Log, TEXT("RoomInfo: opened for %s room"), bLocal ? TEXT("local") : TEXT("online"));
}

void UMainSceneWidget::HandleRoomInfoCloseClicked()
{
	if (!CloseHostedRoomInfo() && RoomInfoWidget)
	{
		RoomInfoWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
	DedicatedSettingsRoomId.Reset();
	bConfirmEosOnCreate = false;
}

void UMainSceneWidget::HandleRoomInfoConfirmClicked()
{
	if (!bRoomInfoReady || bRoomInfoUpdatePending || bRoomUidQuickAddPending || !RoomInfoWidget || !RoomInfoWidget->IsVisible())
	{
		return;
	}
	FMyBondageLifeRoomSettings Settings;
	FString Error;
	if (!ReadRoomInfoSettings(Settings, Error))
	{
		ShowRoomInfoError(Error);
		return;
	}

	if (!DedicatedSettingsRoomId.IsEmpty())
	{
		if (auto* Rooms = GetRoomService())
		{
			Settings.MapName = bDedicatedSettingsMapLocked ? FString() : SelectedRoomMap;
			if (!Settings.MapName.IsEmpty() && UMyBondageLifeSessionSubsystem::FindRoomMapPackage(Settings.MapName).IsEmpty())
			{
				ShowRoomInfoError(TEXT("所选地图不可用"));
				return;
			}
			bRoomInfoUpdatePending = true;
			RoomInfoWidget->SetIsEnabled(false);
			const bool bChangePassword = !TrimField(ReadInputText(
				FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_Input_RoomSecretWord")))).IsEmpty();
			Rooms->UpdateDedicatedSettings(DedicatedSettingsRoomId, Settings, bChangePassword,
				[WeakThis = TWeakObjectPtr(this)](const FText& SaveError)
				{
					if (auto* Self = WeakThis.Get())
					{
						Self->bRoomInfoUpdatePending = false;
						if (Self->RoomInfoWidget) { Self->RoomInfoWidget->SetIsEnabled(true); }
						if (SaveError.IsEmpty())
						{
							const bool bOpenedFromGame = Self->bEditingHostedRoom;
							Self->HandleRoomInfoCloseClicked();
							if (!bOpenedFromGame) { Self->OpenDedicatedPanel(false); }
						}
						else { Self->ShowRoomInfoError(SaveError.ToString()); }
					}
				});
		}
		return;
	}

	if (bEditingHostedRoom)
	{
		auto* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr;
		if (!Session || !Session->IsHosting() || !Session->IsInSession())
		{
			ShowRoomInfoError(TEXT("只有房主可以修改房间信息"));
			return;
		}
		const bool bChangePassword = !TrimField(ReadInputText(
			FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_Input_RoomSecretWord")))).IsEmpty();
		if (!bChangePassword)
		{
			Settings.Password = Session->GetRoomSettings().Password;
		}
		bRoomInfoUpdatePending = true;
		RoomInfoWidget->SetIsEnabled(false);
		Session->UpdateHostedRoomSettings(Settings, bChangePassword,
			[WeakThis = TWeakObjectPtr<UMainSceneWidget>(this)](const FText& SaveError)
			{
				auto* Self = WeakThis.Get();
				if (!Self)
				{
					return;
				}
				Self->bRoomInfoUpdatePending = false;
				if (Self->RoomInfoWidget)
				{
					Self->RoomInfoWidget->SetIsEnabled(true);
				}
				if (SaveError.IsEmpty())
				{
					Self->CloseHostedRoomInfo();
				}
				else
				{
					Self->ShowRoomInfoError(SaveError.ToString());
				}
			});
		return;
	}

	Settings.MapName = SelectedRoomMap;
	if (UMyBondageLifeSessionSubsystem::FindRoomMapPackage(Settings.MapName).IsEmpty())
	{
		ShowRoomInfoError(TEXT("所选地图不可用"));
		return;
	}

	const bool bLocal = bPendingLocalRoom;
	if (!bLocal && bConfirmEosOnCreate)
	{
		const auto* EOS = GetGameInstance()->GetSubsystem<UMyBondageLifeEOSSubsystem>();
		if (!EOS || !EOS->IsLoggedIn() || EOS->GetProductUserId().IsEmpty())
		{
			ShowRoomInfoError(TEXT("EOS 尚未就绪，请稍后再次确认"));
			return;
		}
		const FString PasswordInput = TrimField(ReadInputText(
			FindWidgetDeep(RoomInfoWidget->WidgetTree, TEXT("W_Room_Input_RoomSecretWord"))));
		if (bEosSavedPassword && PasswordInput.IsEmpty())
		{
			ShowRoomInfoError(TEXT("原房间设有密码，请输入房间密码，或输入“清除”确认取消密码"));
			return;
		}
	}
	if (RoomInfoWidget) { RoomInfoWidget->SetVisibility(ESlateVisibility::Collapsed); }

	if (UMyBondageLifeSessionSubsystem* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr)
	{
		Session->SetRoomSettings(Settings);
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("RoomInfo: confirm %s room name=%s max=%d mode=%d"), bLocal ? TEXT("local") : TEXT("online"), *Settings.Name, Settings.MaxPlayers, Settings.VisitMode);
	if (bLocal) { CreateLocalRoom(); }
	else
	{
		if (bConfirmEosOnCreate)
		{
			if (auto* Rooms = GetRoomService()) { Rooms->ConfirmEosHosting(); }
		}
		bConfirmEosOnCreate = false;
		CreateRoom();
	}
}

void UMainSceneWidget::HandleOnlineRoomPasswordConfirmed(const FString& Password)
{
	if (!PendingOnlineRoomId.IsEmpty())
	{
		if (UMyBondageLifeRoomSubsystem* Rooms = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeRoomSubsystem>() : nullptr)
		{
			if (UMyBondageLifeSessionSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr)
			{
				int32 ModeValue = PendingOnlineRoomVisitMode == TEXT("admin") ? 1 : (PendingOnlineRoomVisitMode == TEXT("admin_whitelist") ? 2 : 0);
				S->SetRoomDisplayMeta(PendingOnlineRoomLanguage, ModeValue);
				S->SetJoinedRoomInfo(PendingOnlineRoomName, PendingOnlineRoomMaxPlayers);
			}
			Rooms->JoinRoom(PendingOnlineRoomId, Password);
		}
	}
	PendingOnlineRoomIndex = -1;
	PendingOnlineRoomId.Reset();
}

void UMainSceneWidget::HandleOnlineRoomPasswordCancelled()
{
	PendingOnlineRoomIndex = -1;
	PendingOnlineRoomId.Reset();
	bJoinInProgress = false;
}
