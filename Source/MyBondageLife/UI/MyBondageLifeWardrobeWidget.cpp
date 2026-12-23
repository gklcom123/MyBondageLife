// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyBondageLifeWardrobeWidget.h"
#include "UI/MyBondageLifeBodyPresetMenu.h"
#include "MyBondageLifeUIStyle.h"
#include "MyBondageLifeRestraintSlotsWidget.h"
#include "MyBondageLifeRestraintPickerWidget.h"
#include "UI/MyBondageLifeLockMenuWidget.h"
#include "UI/MyBondageLifeLockInputWidget.h"
#include "UI/MyBondageLifeOutfitWidgets.h"
#include "UI/MyBondageLifeHandItemWidgets.h"
#include "UI/MyBondageLifeColorPickerWidget.h"
#include "UI/MyBondageLifeRestraintSlotsWidget.h"
#include "Core/MyBondageLifeOutfitCatalog.h"
#include "MyBondageLifePlayerController.h"
#include "EngineUtils.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "MyBondageLifeCharacter.h"

#include "Blueprint/WidgetTree.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Core/MyBondageLifeHairCatalog.h"
#include "Core/MyBondageLifeSkinCatalog.h"
#include "Core/MyBondageLifeRestraintCatalog.h"
#include "Engine/Texture2D.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "MyBondageLife.h"
#include "UObject/ConstructorHelpers.h"
#include "Input/Reply.h"

#include "Core/MyBondageLifeMakeupCatalog.h"

#include "Core/MyBondageLifeEyeCatalog.h"

#include "Core/MyBondageLifeSkinColorCatalog.h"

namespace
{
	// Canvas units are 1.5x the viewport pixels at the default UI scale.
	constexpr float WardrobeEntryIconSize = 64.0f;
	constexpr float WardrobeEntryPositionX = 930.0f;
	constexpr float WardrobeEntryPositionY = -30.0f;

	constexpr float WardrobePanelWidth = 1500.0f;
	constexpr float WardrobePanelHeight = 840.0f;
	constexpr float WardrobeCloseSize = 52.0f;

	constexpr float TabWidth = 230.0f;
	constexpr float TabHeight = 84.0f;
	constexpr float TabGap = 18.0f;

	/** Height presets: 娇小 / 普通 / 高大. */
	const float HeightPresets[] = { 0.9f, 0.95f, 1.0f, 1.05f, 1.1f };   // 服务端只接受这 5 档
	const TCHAR* HeightLabels[] = {
		TEXT("\u5A07\u5C0F"),   // 娇小  0.90
		TEXT("\u8F83\u5C0F"),   // 较小  0.95
		TEXT("\u666E\u901A"),   // 普通  1.00
		TEXT("\u8F83\u5927"),   // 较大  1.05
		TEXT("\u9AD8\u5927")    // 高大  1.10
	};
	constexpr int32 HeightPresetCount = UE_ARRAY_COUNT(HeightPresets);

	const TCHAR* WardrobeEntryText = TEXT("\u8863\u67DC\uFF08B\uFF09");   // 衣柜（B）
	const TCHAR* WardrobeTitleText = TEXT("\u8863\u67DC");                // 衣柜
	const TCHAR* BodyTabText = TEXT("\u8EAB\u4F53");                      // 身体
	const TCHAR* AppearanceTabText = TEXT("\u5916\u89C2");                // 外观
	const TCHAR* RestraintTabText = TEXT("\u62D8\u675F");                 // 拘束
	const TCHAR* HeightCaptionText = TEXT("\u8EAB\u9AD8\uFF1A");          // 身高：
}

UMyBondageLifeWardrobeWidget::UMyBondageLifeWardrobeWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Full screen overlay must not swallow clicks meant for the layers below it.
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// Hard reference so the icon is cooked into packaged builds.
	static ConstructorHelpers::FObjectFinder<UTexture2D> WardrobeIconFinder(
		TEXT("/Game/2DAssest/UI/UI_Wardrobe.UI_Wardrobe"));
	if (WardrobeIconFinder.Succeeded())
	{
		WardrobeIconTexture = WardrobeIconFinder.Object;
	}
}

TSharedRef<SWidget> UMyBondageLifeWardrobeWidget::RebuildWidget()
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

void UMyBondageLifeWardrobeWidget::BuildLayout()
{
	// A designed widget blueprint wins over the code-built layout.
	if (TryAdoptBlueprintLayout())
	{
		WireAdoptedLayout();
		BuildRestraintSlots();
		BuildOutfitSlots();
		RefreshOutfitSlots();
		RefreshRestraintSlots();
		RefreshAutoCancelAllOutfitButton();
		RefreshHeightLabel();
		RefreshHairLabel();
		RefreshSkinLabel();
		SelectTab(0);
		OnLayoutBuilt();
		return;
	}

	// Reuse the asset's root canvas when the widget blueprint already has one.
	RootCanvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!RootCanvas)
	{
		RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("WardrobeRoot"));
		WidgetTree->RootWidget = RootCanvas;
	}
	RootCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// ------------------------------------------------------------------ panel
	PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("WardrobePanel"));
	PanelBorder->SetBrushColor(FLinearColor(1.0f, 1.0f, 1.0f, 1.0f));
	if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(PanelBorder))
	{
		PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetSize(FVector2D(WardrobePanelWidth, WardrobePanelHeight));
		PanelSlot->SetZOrder(30);
	}
	PanelBorder->SetVisibility(ESlateVisibility::Collapsed);

	UCanvasPanel* PanelCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("WardrobeCanvas"));
	PanelBorder->AddChild(PanelCanvas);

	// Close button
	USizeBox* CloseSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	CloseSize->SetWidthOverride(WardrobeCloseSize);
	CloseSize->SetHeightOverride(WardrobeCloseSize);
	if (UCanvasPanelSlot* CloseSlot = PanelCanvas->AddChildToCanvas(CloseSize))
	{
		CloseSlot->SetAnchors(FAnchors(1.0f, 0.0f, 1.0f, 0.0f));
		CloseSlot->SetAlignment(FVector2D(1.0f, 0.0f));
		CloseSlot->SetPosition(FVector2D(-18.0f, 18.0f));
	}

	UButton* CloseButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	CloseButton->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleCloseButtonClicked);
	CloseSize->AddChild(CloseButton);

	UTextBlock* CloseLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	CloseLabel->SetText(FText::FromString(TEXT("X")));
	CloseLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	CloseLabel->SetJustification(ETextJustify::Center);
	{
		FSlateFontInfo CloseFont = CloseLabel->GetFont();
		CloseFont.Size = 20;
		CloseFont.FontObject = MyBondageLifeUI::LoadUIFont();
		CloseLabel->SetFont(CloseFont);
	}
	CloseButton->AddChild(CloseLabel);

	// --------------------------------------------------------------- tab buttons
	auto AddTab = [this, PanelCanvas](const TCHAR* LabelText, float OffsetX)
	{
		USizeBox* TabSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		TabSize->SetWidthOverride(TabWidth);
		TabSize->SetHeightOverride(TabHeight);
		if (UCanvasPanelSlot* TabSlot = PanelCanvas->AddChildToCanvas(TabSize))
		{
			TabSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			TabSlot->SetAlignment(FVector2D(0.0f, 0.0f));
			TabSlot->SetPosition(FVector2D(OffsetX, 20.0f));

			// Without auto size the canvas slot collapses and the tab shrinks to its
			// text, which clips the caption.
			TabSlot->SetAutoSize(true);
		}

		UButton* TabButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		TabSize->AddChild(TabButton);

		UTextBlock* TabLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		TabLabel->SetText(FText::FromString(LabelText));
		TabLabel->SetJustification(ETextJustify::Center);
		TabLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.5f, 0.5f, 0.5f)));
		{
			FSlateFontInfo TabFont = TabLabel->GetFont();
			TabFont.Size = 24;
			TabFont.FontObject = MyBondageLifeUI::LoadUIFont();
			TabLabel->SetFont(TabFont);
		}
		TabButton->AddChild(TabLabel);

		return TabButton;
	};

	UButton* BodyTab = AddTab(BodyTabText, 56.0f);
	BodyTabLabel = Cast<UTextBlock>(BodyTab->GetChildAt(0));
	BodyTab->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleBodyTabClicked);

	UButton* AppearanceTab = AddTab(AppearanceTabText, 56.0f + TabWidth + TabGap);
	AppearanceTabLabel = Cast<UTextBlock>(AppearanceTab->GetChildAt(0));
	AppearanceTab->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleAppearanceTabClicked);

	UButton* RestraintTab = AddTab(RestraintTabText, 56.0f + (TabWidth + TabGap) * 2.0f);
	RestraintTabLabel = Cast<UTextBlock>(RestraintTab->GetChildAt(0));
	RestraintTab->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleRestraintTabClicked);

	// ------------------------------------------------------------------ pages
	auto AddPage = [this, PanelCanvas](const FName& WidgetName)
	{
		UCanvasPanel* Page = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), WidgetName);
		if (UCanvasPanelSlot* PageSlot = PanelCanvas->AddChildToCanvas(Page))
		{
			PageSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
			PageSlot->SetOffsets(FMargin(0.0f));
			PageSlot->SetZOrder(5);
		}
		return Page;
	};

	BodyPage = AddPage(TEXT("WardrobeBodyPage"));
	AppearancePage = AddPage(TEXT("WardrobeAppearancePage"));
	RestraintPage = AddPage(TEXT("WardrobeRestraintPage"));

	BuildRestraintSlots();
	BuildOutfitSlots();
	RefreshOutfitSlots();

	// Body page: "身高： < 普通 >"
	UTextBlock* HeightCaption = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	HeightCaption->SetText(FText::FromString(HeightCaptionText));
	HeightCaption->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	{
		FSlateFontInfo CaptionFont = HeightCaption->GetFont();
		CaptionFont.Size = 28;
		CaptionFont.FontObject = MyBondageLifeUI::LoadUIFont();
		HeightCaption->SetFont(CaptionFont);
	}
	if (UCanvasPanelSlot* CaptionSlot = BodyPage->AddChildToCanvas(HeightCaption))
	{
		CaptionSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		CaptionSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		CaptionSlot->SetPosition(FVector2D(56.0f, 240.0f));
		CaptionSlot->SetAutoSize(true);
	}

	auto AddArrow = [this](const TCHAR* LabelText, float OffsetX)
	{
		USizeBox* ArrowSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		ArrowSize->SetWidthOverride(76.0f);
		ArrowSize->SetHeightOverride(64.0f);
		if (UCanvasPanelSlot* ArrowSlot = BodyPage->AddChildToCanvas(ArrowSize))
		{
			ArrowSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			ArrowSlot->SetAlignment(FVector2D(0.0f, 0.0f));
			ArrowSlot->SetPosition(FVector2D(OffsetX, 220.0f));
			ArrowSlot->SetAutoSize(true);
		}

		UButton* ArrowButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		ArrowSize->AddChild(ArrowButton);

		UTextBlock* ArrowLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		ArrowLabel->SetText(FText::FromString(LabelText));
		ArrowLabel->SetJustification(ETextJustify::Center);
		ArrowLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
		{
			FSlateFontInfo ArrowFont = ArrowLabel->GetFont();
			ArrowFont.Size = 30;
			ArrowFont.FontObject = MyBondageLifeUI::LoadUIFont();
			ArrowLabel->SetFont(ArrowFont);
		}
		ArrowButton->AddChild(ArrowLabel);

		return ArrowButton;
	};

	HeightDownButton = AddArrow(TEXT("<"), 180.0f);
	HeightDownButton->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHeightDownClicked);
	HeightDownLabel = Cast<UTextBlock>(HeightDownButton->GetChildAt(0));

	HeightValueLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	HeightValueLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	HeightValueLabel->SetJustification(ETextJustify::Center);
	{
		FSlateFontInfo ValueFont = HeightValueLabel->GetFont();
		ValueFont.Size = 28;
		ValueFont.FontObject = MyBondageLifeUI::LoadUIFont();
		HeightValueLabel->SetFont(ValueFont);
	}
	if (UCanvasPanelSlot* ValueSlot = BodyPage->AddChildToCanvas(HeightValueLabel))
	{
		ValueSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		ValueSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		ValueSlot->SetPosition(FVector2D(276.0f, 232.0f));
		ValueSlot->SetSize(FVector2D(170.0f, 44.0f));
	}

	HeightUpButton = AddArrow(TEXT(">"), 470.0f);
	HeightUpButton->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHeightUpClicked);
	HeightUpLabel = Cast<UTextBlock>(HeightUpButton->GetChildAt(0));

	// ------------------------------------------------------- hair row (below)
	UTextBlock* HairCaption = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	HairCaption->SetText(FText::FromString(TEXT("\u53D1\u578B\uFF1A")));   // 发型：
	HairCaption->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	{
		FSlateFontInfo CaptionFont = HairCaption->GetFont();
		CaptionFont.Size = 28;
		CaptionFont.FontObject = MyBondageLifeUI::LoadUIFont();
		HairCaption->SetFont(CaptionFont);
	}
	if (UCanvasPanelSlot* CaptionSlot = BodyPage->AddChildToCanvas(HairCaption))
	{
		CaptionSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		CaptionSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		CaptionSlot->SetPosition(FVector2D(56.0f, 350.0f));
		CaptionSlot->SetAutoSize(true);
	}

	auto AddHairArrow = [this](const TCHAR* LabelText, float OffsetX)
	{
		USizeBox* ArrowSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		ArrowSize->SetWidthOverride(76.0f);
		ArrowSize->SetHeightOverride(64.0f);
		if (UCanvasPanelSlot* ArrowSlot = BodyPage->AddChildToCanvas(ArrowSize))
		{
			ArrowSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			ArrowSlot->SetAlignment(FVector2D(0.0f, 0.0f));
			ArrowSlot->SetPosition(FVector2D(OffsetX, 330.0f));
			ArrowSlot->SetAutoSize(true);
		}

		UButton* ArrowButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		ArrowSize->AddChild(ArrowButton);

		UTextBlock* ArrowLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		ArrowLabel->SetText(FText::FromString(LabelText));
		ArrowLabel->SetJustification(ETextJustify::Center);
		ArrowLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
		{
			FSlateFontInfo ArrowFont = ArrowLabel->GetFont();
			ArrowFont.Size = 30;
			ArrowFont.FontObject = MyBondageLifeUI::LoadUIFont();
			ArrowLabel->SetFont(ArrowFont);
		}
		ArrowButton->AddChild(ArrowLabel);

		return ArrowButton;
	};

	HairDownButton = AddHairArrow(TEXT("<"), 180.0f);
	HairDownButton->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHairDownClicked);
	HairDownLabel = Cast<UTextBlock>(HairDownButton->GetChildAt(0));

	HairValueLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	HairValueLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	HairValueLabel->SetJustification(ETextJustify::Center);
	{
		FSlateFontInfo ValueFont = HairValueLabel->GetFont();
		ValueFont.Size = 28;
		ValueFont.FontObject = MyBondageLifeUI::LoadUIFont();
		HairValueLabel->SetFont(ValueFont);
	}
	if (UCanvasPanelSlot* HairValueSlot = BodyPage->AddChildToCanvas(HairValueLabel))
	{
		HairValueSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		HairValueSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		HairValueSlot->SetPosition(FVector2D(276.0f, 342.0f));
		HairValueSlot->SetSize(FVector2D(170.0f, 44.0f));
	}

	HairUpButton = AddHairArrow(TEXT(">"), 470.0f);
	HairUpButton->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHairUpClicked);
	HairUpLabel = Cast<UTextBlock>(HairUpButton->GetChildAt(0));

	// ------------------------------------------------------- skin row (below hair)
	UTextBlock* SkinCaption = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	SkinCaption->SetText(FText::FromString(TEXT("\u76AE\u80A4\uFF1A")));
	SkinCaption->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	{
		FSlateFontInfo CaptionFont = SkinCaption->GetFont();
		CaptionFont.Size = 28;
		CaptionFont.FontObject = MyBondageLifeUI::LoadUIFont();
		SkinCaption->SetFont(CaptionFont);
	}
	if (UCanvasPanelSlot* SkinCaptionSlot = BodyPage->AddChildToCanvas(SkinCaption))
	{
		SkinCaptionSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		SkinCaptionSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		SkinCaptionSlot->SetPosition(FVector2D(56.0f, 450.0f));
		SkinCaptionSlot->SetAutoSize(true);
	}

	SkinDownButton = AddHairArrow(TEXT("<"), 180.0f);
	if (UCanvasPanelSlot* SkinDownSlot = Cast<UCanvasPanelSlot>(SkinDownButton->GetParent()->Slot))
	{
		SkinDownSlot->SetPosition(FVector2D(180.0f, 430.0f));
	}
	SkinDownButton->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleSkinDownClicked);
	SkinDownLabel = Cast<UTextBlock>(SkinDownButton->GetChildAt(0));

	SkinValueLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	SkinValueLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	SkinValueLabel->SetJustification(ETextJustify::Center);
	{
		FSlateFontInfo ValueFont = SkinValueLabel->GetFont();
		ValueFont.Size = 28;
		ValueFont.FontObject = MyBondageLifeUI::LoadUIFont();
		SkinValueLabel->SetFont(ValueFont);
	}
	if (UCanvasPanelSlot* SkinValueSlot = BodyPage->AddChildToCanvas(SkinValueLabel))
	{
		SkinValueSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		SkinValueSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		SkinValueSlot->SetPosition(FVector2D(276.0f, 442.0f));
		SkinValueSlot->SetSize(FVector2D(170.0f, 44.0f));
	}

	SkinUpButton = AddHairArrow(TEXT(">"), 470.0f);
	if (UCanvasPanelSlot* SkinUpSlot = Cast<UCanvasPanelSlot>(SkinUpButton->GetParent()->Slot))
	{
		SkinUpSlot->SetPosition(FVector2D(470.0f, 430.0f));
	}
	SkinUpButton->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleSkinUpClicked);
	SkinUpLabel = Cast<UTextBlock>(SkinUpButton->GetChildAt(0));

	// --------------------------------------------------------- makeup row
	UTextBlock* MakeupCaption = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	MakeupCaption->SetText(FText::FromString(TEXT("\u5986\u5BB9\uFF1A")));
	MakeupCaption->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	{
		FSlateFontInfo CaptionFont = MakeupCaption->GetFont();
		CaptionFont.Size = 28;
		CaptionFont.FontObject = MyBondageLifeUI::LoadUIFont();
		MakeupCaption->SetFont(CaptionFont);
	}
	if (UCanvasPanelSlot* MakeupCaptionSlot = BodyPage->AddChildToCanvas(MakeupCaption))
	{
		MakeupCaptionSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		MakeupCaptionSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		MakeupCaptionSlot->SetPosition(FVector2D(56.0f, 550.0f));
		MakeupCaptionSlot->SetAutoSize(true);
	}

	MakeupDownButton = AddHairArrow(TEXT("<"), 180.0f);
	if (UCanvasPanelSlot* MakeupDownSlot = Cast<UCanvasPanelSlot>(MakeupDownButton->GetParent()->Slot))
	{
		MakeupDownSlot->SetPosition(FVector2D(180.0f, 530.0f));
	}
	MakeupDownButton->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleMakeupDownClicked);

	MakeupValueLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	MakeupValueLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	MakeupValueLabel->SetJustification(ETextJustify::Center);
	{
		FSlateFontInfo ValueFont = MakeupValueLabel->GetFont();
		ValueFont.Size = 28;
		ValueFont.FontObject = MyBondageLifeUI::LoadUIFont();
		MakeupValueLabel->SetFont(ValueFont);
	}
	if (UCanvasPanelSlot* MakeupValueSlot = BodyPage->AddChildToCanvas(MakeupValueLabel))
	{
		MakeupValueSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		MakeupValueSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		MakeupValueSlot->SetPosition(FVector2D(276.0f, 542.0f));
		MakeupValueSlot->SetSize(FVector2D(170.0f, 44.0f));
	}

	MakeupUpButton = AddHairArrow(TEXT(">"), 470.0f);
	if (UCanvasPanelSlot* MakeupUpSlot = Cast<UCanvasPanelSlot>(MakeupUpButton->GetParent()->Slot))
	{
		MakeupUpSlot->SetPosition(FVector2D(470.0f, 530.0f));
	}
	MakeupUpButton->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleMakeupUpClicked);

	RefreshMakeupLabel();

	// ------------------------------------------------------------ eye row
	UTextBlock* EyeCaption = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	EyeCaption->SetText(FText::FromString(TEXT("\u773C\u775B\uFF1A")));
	EyeCaption->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	{
		FSlateFontInfo CaptionFont = EyeCaption->GetFont();
		CaptionFont.Size = 28;
		CaptionFont.FontObject = MyBondageLifeUI::LoadUIFont();
		EyeCaption->SetFont(CaptionFont);
	}
	if (UCanvasPanelSlot* EyeCaptionSlot = BodyPage->AddChildToCanvas(EyeCaption))
	{
		EyeCaptionSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		EyeCaptionSlot->SetPosition(FVector2D(56.0f, 650.0f));
		EyeCaptionSlot->SetAutoSize(true);
	}

	EyeDownButton = AddHairArrow(TEXT("<"), 180.0f);
	if (UCanvasPanelSlot* EyeDownSlot = Cast<UCanvasPanelSlot>(EyeDownButton->GetParent()->Slot))
	{
		EyeDownSlot->SetPosition(FVector2D(180.0f, 630.0f));
	}
	EyeDownButton->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleEyeDownClicked);

	EyeValueLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	EyeValueLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	EyeValueLabel->SetJustification(ETextJustify::Center);
	{
		FSlateFontInfo ValueFont = EyeValueLabel->GetFont();
		ValueFont.Size = 28;
		ValueFont.FontObject = MyBondageLifeUI::LoadUIFont();
		EyeValueLabel->SetFont(ValueFont);
	}
	if (UCanvasPanelSlot* EyeValueSlot = BodyPage->AddChildToCanvas(EyeValueLabel))
	{
		EyeValueSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		EyeValueSlot->SetPosition(FVector2D(276.0f, 642.0f));
		EyeValueSlot->SetSize(FVector2D(170.0f, 44.0f));
	}

	EyeUpButton = AddHairArrow(TEXT(">"), 470.0f);
	if (UCanvasPanelSlot* EyeUpSlot = Cast<UCanvasPanelSlot>(EyeUpButton->GetParent()->Slot))
	{
		EyeUpSlot->SetPosition(FVector2D(470.0f, 630.0f));
	}
	EyeUpButton->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleEyeUpClicked);

	RefreshEyeLabel();
	// ------------------------------------------------- body proportion rows
	auto AddProportionRow = [this, &AddHairArrow](const TCHAR* Caption, float Y, int32 Kind, TObjectPtr<UButton>& DownOut, TObjectPtr<UTextBlock>& ValueOut, TObjectPtr<UButton>& UpOut)
	{
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Label->SetText(FText::FromString(Caption));
		Label->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
		{
			FSlateFontInfo CaptionFont = Label->GetFont();
			CaptionFont.Size = 28;
			CaptionFont.FontObject = MyBondageLifeUI::LoadUIFont();
			Label->SetFont(CaptionFont);
		}
		if (UCanvasPanelSlot* CaptionSlot = BodyPage->AddChildToCanvas(Label))
		{
			CaptionSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			CaptionSlot->SetPosition(FVector2D(56.0f, Y + 20.0f));
			CaptionSlot->SetAutoSize(true);
		}

		DownOut = AddHairArrow(TEXT("<"), 180.0f);
		if (UCanvasPanelSlot* DownSlot = Cast<UCanvasPanelSlot>(DownOut->GetParent()->Slot))
		{
			DownSlot->SetPosition(FVector2D(180.0f, Y));
		}
		switch (Kind)
		{
		case 0: DownOut->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleBreastDownClicked); break;
		case 3: DownOut->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleSkinColorDownClicked); break;
		case 1: DownOut->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleWaistDownClicked); break;
		default: DownOut->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleThighDownClicked); break;
		}

		ValueOut = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		ValueOut->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
		ValueOut->SetJustification(ETextJustify::Center);
		{
			FSlateFontInfo ValueFont = ValueOut->GetFont();
			ValueFont.Size = 28;
			ValueFont.FontObject = MyBondageLifeUI::LoadUIFont();
			ValueOut->SetFont(ValueFont);
		}
		if (UCanvasPanelSlot* ValueSlot = BodyPage->AddChildToCanvas(ValueOut))
		{
			ValueSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			ValueSlot->SetPosition(FVector2D(276.0f, Y + 12.0f));
			ValueSlot->SetSize(FVector2D(170.0f, 44.0f));
		}

		UpOut = AddHairArrow(TEXT(">"), 470.0f);
		if (UCanvasPanelSlot* UpSlot = Cast<UCanvasPanelSlot>(UpOut->GetParent()->Slot))
		{
			UpSlot->SetPosition(FVector2D(470.0f, Y));
		}
		switch (Kind)
		{
		case 0: UpOut->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleBreastUpClicked); break;
		case 3: UpOut->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleSkinColorUpClicked); break;
		case 1: UpOut->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleWaistUpClicked); break;
		default: UpOut->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleThighUpClicked); break;
		}
	};

	AddProportionRow(TEXT("\u4E73\u623F\uFF1A"), 730.0f, 0, BreastDownButton, BreastValueLabel, BreastUpButton);
	AddProportionRow(TEXT("\u4E0A\u8EAB\u5C3A\u5BF8\uFF1A"), 830.0f, 1, WaistDownButton, WaistValueLabel, WaistUpButton);
	AddProportionRow(TEXT("\u4E0B\u8EAB\u5C3A\u5BF8\uFF1A"), 930.0f, 2, ThighDownButton, ThighValueLabel, ThighUpButton);
	AddProportionRow(TEXT("\u80A4\u8272\uFF1A"), 1030.0f, 3, SkinColorDownButton, SkinColorValueLabel, SkinColorUpButton);
	RefreshSkinColorLabel();

	RefreshBodyProportionLabels();

	RefreshSkinLabel();

	SelectTab(0);


	OnLayoutBuilt();
}

void UMyBondageLifeWardrobeWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr)
	{
		Account->OnRestraintsChanged.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleRestraintsChanged);
		Account->OnSkinChanged.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleSkinChanged);
		Account->OnBodyPresetApplied.AddUObject(this, &UMyBondageLifeWardrobeWidget::RefreshBodyFromAccount);
	}

	RefreshBodyFromAccount();

	// W_Show is part of the designed widget tree but is only meaningful while the
	// wardrobe is open; the controller calls SetPanelOpen(false) right after adding
	// us to the viewport.
	if (ShowCanvas)
	{
		ShowCanvas->SetVisibility(ESlateVisibility::Collapsed);
	}
	SetCharacterPreviewActive(false);
}

void UMyBondageLifeWardrobeWidget::NativeDestruct()
{
	DestroyCharacterPreview();

	if (OutfitPicker)
	{
		OutfitPicker->RemoveFromParent();
		OutfitPicker = nullptr;
	}
	if (HandItemPicker)
	{
		HandItemPicker->RemoveFromParent();
		HandItemPicker = nullptr;
	}
	CloseLockUnlock();
	PendingViewedSlot = INDEX_NONE;
	if (BodyPresetMenu)
	{
		BodyPresetMenu->Close();
	}
	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->OnRestraintsChanged.RemoveDynamic(this, &UMyBondageLifeWardrobeWidget::HandleRestraintsChanged);
		Account->OnSkinChanged.RemoveDynamic(this, &UMyBondageLifeWardrobeWidget::HandleSkinChanged);
		Account->OnBodyPresetApplied.RemoveAll(this);
		Account->OnHandItemChanged.RemoveDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHandItemChanged);
		Account->OnAccountHandItemChanged.RemoveDynamic(this, &UMyBondageLifeWardrobeWidget::HandleAccountHandItemChanged);
	}
	Super::NativeDestruct();
}

void UMyBondageLifeWardrobeWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!bCharacterPreviewActive)
	{
		return;
	}

	if (bCharacterPreviewLoadingVisible)
	{
		CharacterPreviewMinimumVisibleTime = FMath::Max(0.0f, CharacterPreviewMinimumVisibleTime - InDeltaTime);
		CharacterPreviewRevealDelay = FMath::Max(0.0f, CharacterPreviewRevealDelay - InDeltaTime);
		if (!bCharacterPreviewRefreshing
			&& CharacterPreviewMinimumVisibleTime <= 0.0f
			&& CharacterPreviewRevealDelay <= 0.0f)
		{
			ShowCharacterPreviewLoading(false);
		}
	}

	UpdateCharacterPreviewRenderTarget();

	CharacterPreviewRefreshTimer -= InDeltaTime;
	if (CharacterPreviewRefreshTimer <= 0.0f)
	{
		CharacterPreviewRefreshTimer = 0.2f;
		RefreshCharacterPreviewTarget();
		RefreshCharacterPreviewComponents();
	}

	UpdateCharacterPreviewCamera();
	UpdateCharacterPreviewLights();
	UpdateCharacterPreviewBackground();
}

FReply UMyBondageLifeWardrobeWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bCharacterPreviewActive && ShowBorder && CharacterPreviewTarget.IsValid()
		&& ShowBorder->GetCachedGeometry().IsUnderLocation(InMouseEvent.GetScreenSpacePosition()))
	{
		CharacterPreviewOrbitYaw = FMath::UnwindDegrees(
			CharacterPreviewOrbitYaw + InMouseEvent.GetWheelDelta() * 15.0f);
		UpdateCharacterPreviewCamera();
		UpdateCharacterPreviewLights();
		UpdateCharacterPreviewBackground();
		return FReply::Handled();
	}

	return Super::NativeOnMouseWheel(InGeometry, InMouseEvent);
}

AMyBondageLifeCharacter* UMyBondageLifeWardrobeWidget::FindCharacterPreviewTarget()
{
	if (bFriendMode && !FriendAccount.IsEmpty())
	{
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AMyBondageLifeCharacter> It(World); It; ++It)
			{
				if (It->GetAccountName().Equals(FriendAccount, ESearchCase::IgnoreCase))
				{
					return *It;
				}
			}
		}
		return nullptr;
	}

	return Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn());
}

void UMyBondageLifeWardrobeWidget::EnsureCharacterPreview()
{
	if (!ShowBorder || !WidgetTree)
	{
		return;
	}

	if (!CharacterPreviewImage)
	{
		CharacterPreviewRootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("W_CharacterPreviewRoot"));
		CharacterPreviewImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("W_CharacterPreview"));
		CharacterPreviewLoadingCover = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("W_CharacterPreviewLoading"));

		if (CharacterPreviewRootOverlay)
		{
			if (CharacterPreviewImage)
			{
				CharacterPreviewImage->SetVisibility(ESlateVisibility::Collapsed);
				CharacterPreviewRootOverlay->AddChild(CharacterPreviewImage);
			}

			if (CharacterPreviewLoadingCover)
			{
				FSlateBrush CoverBrush;
				CoverBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
				CoverBrush.TintColor = FSlateColor(FLinearColor(0.86f, 0.82f, 0.74f, 1.0f));
				CoverBrush.OutlineSettings.CornerRadii = FVector4(35.0f, 35.0f, 35.0f, 35.0f);
				CoverBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
				CharacterPreviewLoadingCover->SetBrush(CoverBrush);
				CharacterPreviewLoadingCover->SetVisibility(ESlateVisibility::Collapsed);

				if (UTextBlock* LoadingLabel = WidgetTree->ConstructWidget<UTextBlock>(
					UTextBlock::StaticClass(), TEXT("W_CharacterPreviewLoadingLabel")))
				{
					LoadingLabel->SetText(FText::FromString(TEXT("刷新中...")));
					LoadingLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.18f, 0.16f, 0.14f, 1.0f)));
					LoadingLabel->SetJustification(ETextJustify::Center);
					LoadingLabel->SetFont(MyBondageLifeUI::Font(30));

					if (UPanelSlot* ContentSlot = CharacterPreviewLoadingCover->SetContent(LoadingLabel))
					{
						if (UBorderSlot* BorderSlot = Cast<UBorderSlot>(ContentSlot))
						{
							BorderSlot->SetHorizontalAlignment(HAlign_Center);
							BorderSlot->SetVerticalAlignment(VAlign_Center);
						}
					}
				}

				CharacterPreviewRootOverlay->AddChild(CharacterPreviewLoadingCover);
			}

			ShowBorder->SetContent(CharacterPreviewRootOverlay);
		}
	}

	UpdateCharacterPreviewRenderTarget();

	if (!CharacterPreviewCapture)
	{
		if (UWorld* World = GetWorld())
		{
			FActorSpawnParameters Params;
			Params.Owner = GetOwningPlayer();
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			CharacterPreviewCapture = World->SpawnActor<ASceneCapture2D>(
				FVector::ZeroVector, FRotator::ZeroRotator, Params);

			if (CharacterPreviewCapture)
			{
				CharacterPreviewCapture->SetReplicates(false);
				CharacterPreviewCapture->SetCanBeDamaged(false);

				if (USceneCaptureComponent2D* Capture = CharacterPreviewCapture->GetCaptureComponent2D())
				{
					Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
					Capture->bCaptureEveryFrame = false;
					Capture->bCaptureOnMovement = false;
					Capture->bAlwaysPersistRenderingState = true;
					Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
					Capture->bUseRayTracingIfEnabled = false;
					Capture->PostProcessSettings.bOverride_FilmGrainIntensity = true;
					Capture->PostProcessSettings.FilmGrainIntensity = 0.0f;
					Capture->PostProcessSettings.bOverride_FilmGrainIntensityShadows = true;
					Capture->PostProcessSettings.FilmGrainIntensityShadows = 0.0f;
					Capture->PostProcessSettings.bOverride_FilmGrainIntensityMidtones = true;
					Capture->PostProcessSettings.FilmGrainIntensityMidtones = 0.0f;
					Capture->PostProcessSettings.bOverride_FilmGrainIntensityHighlights = true;
					Capture->PostProcessSettings.FilmGrainIntensityHighlights = 0.0f;
				}
			}
		}
	}

	EnsureCharacterPreviewLights();
	EnsureCharacterPreviewBackground();

	if (CharacterPreviewCapture)
	{
		if (USceneCaptureComponent2D* Capture = CharacterPreviewCapture->GetCaptureComponent2D())
		{
			Capture->TextureTarget = CharacterPreviewRenderTarget;
		}
	}
}

void UMyBondageLifeWardrobeWidget::EnsureCharacterPreviewLights()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	auto SpawnLight = [this, World](TObjectPtr<APointLight>& OutLight,
		float Intensity, float AttenuationRadius, const FLinearColor& Color)
	{
		if (OutLight)
		{
			return;
		}

		FActorSpawnParameters Params;
		Params.Owner = GetOwningPlayer();
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		OutLight = World->SpawnActor<APointLight>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (!OutLight)
		{
			return;
		}

		OutLight->SetReplicates(false);
		OutLight->SetCanBeDamaged(false);
		if (UPointLightComponent* LightComponent = OutLight->PointLightComponent)
		{
			LightComponent->SetMobility(EComponentMobility::Movable);
			LightComponent->SetIntensity(Intensity);
			LightComponent->SetAttenuationRadius(AttenuationRadius);
			LightComponent->SetLightColor(Color, true);
			LightComponent->SetCastShadows(false);
			LightComponent->SetSpecularScale(0.5f);
			LightComponent->SetIndirectLightingIntensity(0.0f);
			LightComponent->SetVolumetricScatteringIntensity(0.0f);
			LightComponent->SetSourceRadius(24.0f);
			LightComponent->SetVisibility(false);
		}
		OutLight->SetActorHiddenInGame(true);
	};

	SpawnLight(CharacterPreviewKeyLight, 4500.0f, 340.0f, FLinearColor(1.0f, 0.92f, 0.84f));
	SpawnLight(CharacterPreviewFillLight, 2000.0f, 300.0f, FLinearColor(0.78f, 0.86f, 1.0f));
	SpawnLight(CharacterPreviewFaceLight, 2500.0f, 260.0f, FLinearColor(1.0f, 0.96f, 0.90f));
}

void UMyBondageLifeWardrobeWidget::EnsureCharacterPreviewBackground()
{
	if (CharacterPreviewBackground || !GetWorld())
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.Owner = GetOwningPlayer();
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	CharacterPreviewBackground = GetWorld()->SpawnActor<AStaticMeshActor>(
		FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!CharacterPreviewBackground)
	{
		return;
	}

	CharacterPreviewBackground->SetReplicates(false);
	CharacterPreviewBackground->SetCanBeDamaged(false);

	UStaticMeshComponent* MeshComponent = CharacterPreviewBackground->GetStaticMeshComponent();
	if (!MeshComponent)
	{
		return;
	}

	// AStaticMeshActor defaults to Static mobility. SetStaticMesh is rejected on a
	// static component at runtime, so make it movable before assigning the mesh.
	MeshComponent->SetMobility(EComponentMobility::Movable);
	if (UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
	{
		MeshComponent->SetStaticMesh(PlaneMesh);
	}
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetGenerateOverlapEvents(false);
	MeshComponent->SetCastShadow(false);
	MeshComponent->SetVisibleInSceneCaptureOnly(true);

	UMaterialInterface* BackgroundMaterial = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/UI/M_WardrobePreviewBackground.M_WardrobePreviewBackground"));
	if (!BackgroundMaterial)
	{
		BackgroundMaterial = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (BackgroundMaterial)
	{
		if (UMaterialInstanceDynamic* BackgroundMID = UMaterialInstanceDynamic::Create(BackgroundMaterial, this))
		{
			BackgroundMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.86f, 0.82f, 0.74f, 1.0f));
			if (BackgroundMaterial->GetPathName().Contains(TEXT("BasicShapeMaterial")))
			{
				BackgroundMID->SetScalarParameterValue(TEXT("Roughness"), 1.0f);
			}
			MeshComponent->SetMaterial(0, BackgroundMID);
		}
		else
		{
			MeshComponent->SetMaterial(0, BackgroundMaterial);
		}
	}

	CharacterPreviewBackground->SetActorScale3D(FVector(20.0f, 20.0f, 1.0f));
	MeshComponent->SetVisibility(true);
}

void UMyBondageLifeWardrobeWidget::SetCharacterPreviewActive(bool bActive)
{
	bCharacterPreviewActive = bActive;

	if (!bActive)
	{
		if (CharacterPreviewCapture)
		{
			if (USceneCaptureComponent2D* Capture = CharacterPreviewCapture->GetCaptureComponent2D())
			{
				Capture->bCaptureEveryFrame = false;
			}
		}
		UpdateCharacterPreviewLights();
		UpdateCharacterPreviewBackground();
		bCharacterPreviewRefreshing = false;
		CharacterPreviewMinimumVisibleTime = 0.0f;
		CharacterPreviewRevealDelay = 0.0f;
		ShowCharacterPreviewLoading(false);
		return;
	}

	EnsureCharacterPreview();
	bCharacterPreviewRefreshing = false;
	CharacterPreviewMinimumVisibleTime = 0.0f;
	CharacterPreviewRevealDelay = 0.0f;
	ShowCharacterPreviewLoading(false);

	USceneCaptureComponent2D* Capture = CharacterPreviewCapture
		? CharacterPreviewCapture->GetCaptureComponent2D() : nullptr;
	if (!Capture)
	{
		return;
	}

	CharacterPreviewRefreshTimer = 0.0f;
	RefreshCharacterPreviewTarget();
	RefreshCharacterPreviewComponents();
	UpdateCharacterPreviewCamera();
	UpdateCharacterPreviewLights();
	UpdateCharacterPreviewBackground();
	Capture->bCaptureEveryFrame = true;
}

void UMyBondageLifeWardrobeWidget::RefreshCharacterPreviewTarget()
{
	AMyBondageLifeCharacter* NewTarget = FindCharacterPreviewTarget();
	if (CharacterPreviewTarget.Get() != NewTarget)
	{
		BindCharacterPreviewTarget(NewTarget);
	}

	if (CharacterPreviewImage)
	{
		const bool bShowImage = NewTarget && !bCharacterPreviewLoadingVisible;
		CharacterPreviewImage->SetVisibility(
			bShowImage ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UMyBondageLifeWardrobeWidget::BindCharacterPreviewTarget(AMyBondageLifeCharacter* NewTarget)
{
	AMyBondageLifeCharacter* OldTarget = CharacterPreviewTarget.Get();
	if (OldTarget == NewTarget)
	{
		return;
	}

	if (OldTarget)
	{
		OldTarget->OnVisualRefreshStarted.RemoveAll(this);
		OldTarget->OnVisualRefreshFinished.RemoveAll(this);
	}

	CharacterPreviewTarget = NewTarget;
	if (NewTarget)
	{
		NewTarget->OnVisualRefreshStarted.AddUObject(
			this, &UMyBondageLifeWardrobeWidget::HandleCharacterVisualRefreshStarted);
		NewTarget->OnVisualRefreshFinished.AddUObject(
			this, &UMyBondageLifeWardrobeWidget::HandleCharacterVisualRefreshFinished);
	}

	bCharacterPreviewRefreshing = false;
	CharacterPreviewMinimumVisibleTime = 0.0f;
	CharacterPreviewRevealDelay = 0.0f;
	ShowCharacterPreviewLoading(false);

	RefreshCharacterPreviewComponents();
	UpdateCharacterPreviewCamera();
	UpdateCharacterPreviewLights();
	UpdateCharacterPreviewBackground();
}

void UMyBondageLifeWardrobeWidget::HandleCharacterVisualRefreshStarted()
{
	if (!bCharacterPreviewActive)
	{
		return;
	}

	bCharacterPreviewRefreshing = true;
	CharacterPreviewRevealDelay = 0.0f;
	CharacterPreviewMinimumVisibleTime = FMath::Max(CharacterPreviewMinimumVisibleTime, 1.0f);
	if (!bCharacterPreviewLoadingVisible)
	{
		ShowCharacterPreviewLoading(true);
	}
}

void UMyBondageLifeWardrobeWidget::HandleCharacterVisualRefreshFinished()
{
	if (!bCharacterPreviewActive)
	{
		return;
	}

	bCharacterPreviewRefreshing = false;
	// Keep the cover up briefly so the capture has rendered the completed model.
	CharacterPreviewRevealDelay = 0.15f;
	if (!bCharacterPreviewLoadingVisible)
	{
		ShowCharacterPreviewLoading(true);
	}
}

void UMyBondageLifeWardrobeWidget::ShowCharacterPreviewLoading(bool bVisible)
{
	bCharacterPreviewLoadingVisible = bVisible;
	if (CharacterPreviewLoadingCover)
	{
		CharacterPreviewLoadingCover->SetVisibility(
			bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (CharacterPreviewImage)
	{
		const bool bShowImage = !bVisible && CharacterPreviewTarget.IsValid();
		CharacterPreviewImage->SetVisibility(
			bShowImage ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UMyBondageLifeWardrobeWidget::RefreshCharacterPreviewComponents()
{
	USceneCaptureComponent2D* Capture = CharacterPreviewCapture
		? CharacterPreviewCapture->GetCaptureComponent2D() : nullptr;
	if (!Capture)
	{
		return;
	}

	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->ClearShowOnlyComponents();

	if (CharacterPreviewBackground)
	{
		if (UStaticMeshComponent* BackgroundComponent = CharacterPreviewBackground->GetStaticMeshComponent())
		{
			Capture->ShowOnlyComponent(BackgroundComponent);
		}
	}

	AMyBondageLifeCharacter* Target = CharacterPreviewTarget.Get();
	if (!Target)
	{
		return;
	}

	// Capture only the character's visual meshes: body, outfits, hair, restraints
	// and held item. Screen-space helper widgets (nameplate / target marker) are
	// deliberately excluded.
	for (UActorComponent* Component : Target->GetComponents())
	{
		if (USkeletalMeshComponent* Skinned = Cast<USkeletalMeshComponent>(Component))
		{
			Capture->ShowOnlyComponent(Skinned);
		}
		else if (UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Component))
		{
			Capture->ShowOnlyComponent(Static);
		}
	}
}

void UMyBondageLifeWardrobeWidget::UpdateCharacterPreviewRenderTarget()
{
	if (!ShowBorder)
	{
		return;
	}

	// Match the render target to the on-screen widget size (including DPI scale)
	// and supersample slightly so the preview stays sharp on high-DPI displays.
	FVector2D AbsoluteSize = ShowBorder->GetCachedGeometry().GetAbsoluteSize();
	if (AbsoluteSize.X < 1.0f || AbsoluteSize.Y < 1.0f)
	{
		// W_Show is 439 wide in the designed layout; this fallback only applies
		// before the first layout pass (or if the widget is collapsed).
		AbsoluteSize = FVector2D(439.0f, 900.0f);
	}

	const float ResolutionScale = 1.5f;
	float TargetWidth = AbsoluteSize.X * ResolutionScale;
	float TargetHeight = AbsoluteSize.Y * ResolutionScale;
	const float MaxDimension = 2048.0f;
	const float LargestTargetDimension = FMath::Max(TargetWidth, TargetHeight);
	if (LargestTargetDimension > MaxDimension)
	{
		const float Scale = MaxDimension / LargestTargetDimension;
		TargetWidth *= Scale;
		TargetHeight *= Scale;
	}
	int32 Width = FMath::Clamp(FMath::RoundToInt(TargetWidth), 128, 2048);
	int32 Height = FMath::Clamp(FMath::RoundToInt(TargetHeight), 128, 2048);

	const bool bJustCreated = !CharacterPreviewRenderTarget;
	const bool bSizeChanged = CharacterPreviewWidth != Width || CharacterPreviewHeight != Height;

	if (!CharacterPreviewRenderTarget)
	{
		CharacterPreviewRenderTarget = NewObject<UTextureRenderTarget2D>(
			this, TEXT("WardrobeCharacterPreviewRT"));
		CharacterPreviewRenderTarget->RenderTargetFormat = RTF_RGBA8_SRGB;
		CharacterPreviewRenderTarget->ClearColor = FLinearColor(0.86f, 0.82f, 0.74f, 1.0f);
		CharacterPreviewRenderTarget->bAutoGenerateMips = false;
		CharacterPreviewRenderTarget->InitAutoFormat(Width, Height);
		CharacterPreviewRenderTarget->UpdateResourceImmediate(true);
	}
	else if (bSizeChanged)
	{
		CharacterPreviewRenderTarget->ResizeTarget(Width, Height);
		CharacterPreviewRenderTarget->UpdateResourceImmediate(true);
	}

	const bool bImageNeedsBrush = CharacterPreviewImage
		&& CharacterPreviewImage->GetBrush().GetResourceObject() != CharacterPreviewRenderTarget;
	if (bJustCreated || bSizeChanged || bImageNeedsBrush)
	{
		CharacterPreviewWidth = Width;
		CharacterPreviewHeight = Height;

		if (CharacterPreviewImage)
		{
			FSlateBrush Brush;
			Brush.SetResourceObject(CharacterPreviewRenderTarget);
			Brush.ImageSize = FVector2D(Width, Height);
			Brush.ImageType = ESlateBrushImageType::FullColor;
			Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
			Brush.OutlineSettings.CornerRadii = FVector4(35.0f, 35.0f, 35.0f, 35.0f);
			Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			CharacterPreviewImage->SetBrush(Brush);
			CharacterPreviewImage->SetColorAndOpacity(FLinearColor::White);
		}
	}
}

void UMyBondageLifeWardrobeWidget::UpdateCharacterPreviewCamera()
{
	USceneCaptureComponent2D* Capture = CharacterPreviewCapture
		? CharacterPreviewCapture->GetCaptureComponent2D() : nullptr;
	AMyBondageLifeCharacter* Target = CharacterPreviewTarget.Get();
	if (!Capture || !Target)
	{
		return;
	}

	float HalfHeight = 96.0f;
	if (const UCapsuleComponent* Capsule = Target->GetCapsuleComponent())
	{
		HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	}

	const float Aspect = CharacterPreviewHeight > 0
		? static_cast<float>(CharacterPreviewWidth) / static_cast<float>(CharacterPreviewHeight)
		: 0.45f;
	const float HalfVerticalFov = FMath::DegreesToRadians(13.0f);
	const float Distance = (HalfHeight * 1.16f) / FMath::Tan(HalfVerticalFov);
	const FRotator YawRotation(0.0f, Target->GetActorRotation().Yaw, 0.0f);
	const FVector Forward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	const FVector Center = Target->GetActorLocation();
	const float OrbitRadians = FMath::DegreesToRadians(CharacterPreviewOrbitYaw);
	const FVector ToCamera = Forward * FMath::Cos(OrbitRadians) + Right * FMath::Sin(OrbitRadians);
	const FVector CameraLocation = Center
		+ ToCamera * Distance
		+ FVector::UpVector * (HalfHeight * 0.08f);
	const FRotator CameraRotation = (Center - CameraLocation).Rotation();

	CharacterPreviewCapture->SetActorLocationAndRotation(CameraLocation, CameraRotation);
	Capture->FOVAngle = FMath::RadiansToDegrees(
		2.0f * FMath::Atan(FMath::Tan(HalfVerticalFov) * Aspect));
}

void UMyBondageLifeWardrobeWidget::UpdateCharacterPreviewBackground()
{
	if (!CharacterPreviewBackground)
	{
		return;
	}

	UStaticMeshComponent* MeshComponent = CharacterPreviewBackground->GetStaticMeshComponent();
	if (!MeshComponent)
	{
		return;
	}

	AMyBondageLifeCharacter* Target = CharacterPreviewTarget.Get();
	const bool bShowBackground = bCharacterPreviewActive && Target != nullptr;
	MeshComponent->SetVisibility(bShowBackground);
	if (!bShowBackground)
	{
		return;
	}

	float HalfHeight = 96.0f;
	if (const UCapsuleComponent* Capsule = Target->GetCapsuleComponent())
	{
		HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	}

	const FRotator YawRotation(0.0f, Target->GetActorRotation().Yaw, 0.0f);
	const FVector Forward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	const FVector Center = Target->GetActorLocation();
	const float OrbitRadians = FMath::DegreesToRadians(CharacterPreviewOrbitYaw);
	const FVector ToCamera = Forward * FMath::Cos(OrbitRadians) + Right * FMath::Sin(OrbitRadians);

	const FVector PlaneLocation = Center - ToCamera * (HalfHeight * 3.0f);
	const FRotator PlaneRotation = FRotationMatrix::MakeFromZ(ToCamera).Rotator();
	CharacterPreviewBackground->SetActorLocationAndRotation(PlaneLocation, PlaneRotation);
}

void UMyBondageLifeWardrobeWidget::UpdateCharacterPreviewLights()
{
	AMyBondageLifeCharacter* Target = CharacterPreviewTarget.Get();
	const bool bShowLights = bCharacterPreviewActive && Target != nullptr;

	auto ApplyLightVisibility = [bShowLights](APointLight* Light)
	{
		if (!Light)
		{
			return;
		}

		Light->SetActorHiddenInGame(!bShowLights);
		if (UPointLightComponent* LightComponent = Light->PointLightComponent)
		{
			LightComponent->SetVisibility(bShowLights);
		}
	};

	ApplyLightVisibility(CharacterPreviewKeyLight);
	ApplyLightVisibility(CharacterPreviewFillLight);
	ApplyLightVisibility(CharacterPreviewFaceLight);
	if (!bShowLights)
	{
		return;
	}

	float HalfHeight = 96.0f;
	if (const UCapsuleComponent* Capsule = Target->GetCapsuleComponent())
	{
		HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	}

	const FRotator YawRotation(0.0f, Target->GetActorRotation().Yaw, 0.0f);
	const FVector Forward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	const FVector Center = Target->GetActorLocation();
	const float OrbitRadians = FMath::DegreesToRadians(CharacterPreviewOrbitYaw);
	const FVector ToCamera = Forward * FMath::Cos(OrbitRadians) + Right * FMath::Sin(OrbitRadians);
	const FVector ViewRight = FVector::CrossProduct(ToCamera, FVector::UpVector).GetSafeNormal();

	if (CharacterPreviewKeyLight)
	{
		CharacterPreviewKeyLight->SetActorLocation(Center
			+ ToCamera * (HalfHeight * 2.0f)
			- ViewRight * (HalfHeight * 0.7f)
			+ FVector::UpVector * (HalfHeight * 0.7f));
	}
	if (CharacterPreviewFillLight)
	{
		CharacterPreviewFillLight->SetActorLocation(Center
			+ ToCamera * (HalfHeight * 1.8f)
			+ ViewRight * (HalfHeight * 0.8f)
			+ FVector::UpVector * (HalfHeight * 0.15f));
	}
	if (CharacterPreviewFaceLight)
	{
		CharacterPreviewFaceLight->SetActorLocation(Center
			+ ToCamera * (HalfHeight * 1.5f)
			+ ViewRight * (HalfHeight * 0.1f)
			+ FVector::UpVector * (HalfHeight * 0.7f));
	}
}

void UMyBondageLifeWardrobeWidget::DestroyCharacterPreview()
{
	bCharacterPreviewActive = false;

	if (AMyBondageLifeCharacter* OldTarget = CharacterPreviewTarget.Get())
	{
		OldTarget->OnVisualRefreshStarted.RemoveAll(this);
		OldTarget->OnVisualRefreshFinished.RemoveAll(this);
	}

	if (CharacterPreviewCapture)
	{
		if (USceneCaptureComponent2D* Capture = CharacterPreviewCapture->GetCaptureComponent2D())
		{
			Capture->bCaptureEveryFrame = false;
			Capture->TextureTarget = nullptr;
		}
		if (IsValid(CharacterPreviewCapture))
		{
			CharacterPreviewCapture->Destroy();
		}
		CharacterPreviewCapture = nullptr;
	}

	auto DestroyLight = [](TObjectPtr<APointLight>& Light)
	{
		if (!Light)
		{
			return;
		}
		Light->SetActorHiddenInGame(true);
		if (UPointLightComponent* LightComponent = Light->PointLightComponent)
		{
			LightComponent->SetVisibility(false);
		}
		if (IsValid(Light))
		{
			Light->Destroy();
		}
		Light = nullptr;
	};
	DestroyLight(CharacterPreviewKeyLight);
	DestroyLight(CharacterPreviewFillLight);
	DestroyLight(CharacterPreviewFaceLight);

	if (CharacterPreviewBackground)
	{
		if (IsValid(CharacterPreviewBackground))
		{
			CharacterPreviewBackground->Destroy();
		}
		CharacterPreviewBackground = nullptr;
	}

	if (ShowBorder && CharacterPreviewRootOverlay)
	{
		ShowBorder->SetContent(nullptr);
	}
	CharacterPreviewRootOverlay = nullptr;
	CharacterPreviewLoadingCover = nullptr;
	CharacterPreviewImage = nullptr;
	CharacterPreviewRenderTarget = nullptr;
	CharacterPreviewTarget = nullptr;
	bCharacterPreviewRefreshing = false;
	bCharacterPreviewLoadingVisible = false;
	CharacterPreviewMinimumVisibleTime = 0.0f;
	CharacterPreviewRevealDelay = 0.0f;
	CharacterPreviewWidth = 0;
	CharacterPreviewHeight = 0;
	CharacterPreviewRefreshTimer = 0.0f;
}

void UMyBondageLifeWardrobeWidget::RefreshBodyFromAccount()
{
	const UGameInstance* GameInstance = GetGameInstance();
	const UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;

	if (Account)
	{
		// Pick the closest preset to whatever the account service stored.
		const float Scale = Account->GetHeightScale();
		int32 BestIndex = 0;
		float BestDelta = FLT_MAX;
		for (int32 Index = 0; Index < HeightPresetCount; ++Index)
		{
			const float Delta = FMath::Abs(HeightPresets[Index] - Scale);
			if (Delta < BestDelta)
			{
				BestDelta = Delta;
				BestIndex = Index;
			}
		}
		HeightIndex = BestIndex;
	}

	RefreshHeightLabel();

	// Hair: start on the style stored on the account (falls back to the first row).
	HairId = FMyBondageLifeHairCatalog::ClampId(Account ? Account->GetHairIndex() : 1);
	RefreshHairLabel();

	// 妆容：默认取账号上保存的编号。
	MakeupId = FMyBondageLifeMakeupCatalog::ClampId(Account ? Account->GetMakeupIndex() : 1);
	RefreshMakeupLabel();

	EyeId = FMyBondageLifeEyeCatalog::ClampId(Account ? Account->GetEyeIndex() : 1);
	RefreshEyeLabel();

	BreastSizeIndex = Account ? FMath::Clamp(Account->GetBreastIndex(), 0, 3) : 1;
	WaistSizeIndex = Account ? FMath::Clamp(Account->GetWaistIndex(), 0, 2) : 1;
	ThighSizeIndex = Account ? FMath::Clamp(Account->GetThighIndex(), 0, 2) : 1;
	ButtSizeIndex = Account ? FMath::Clamp(Account->GetButtIndex(), 0, 2) : 1;
	ShoulderSizeIndex = Account ? FMath::Clamp(Account->GetShoulderIndex(), 0, 1) : 0;
	IdlePoseIndex = Account ? FMath::Clamp(Account->GetIdlePose(), 0, 2) : 0;
	WalkPoseIndex = Account ? FMath::Clamp(Account->GetWalkPose(), 0, 1) : 0;
	SkinColorId = FMyBondageLifeSkinColorCatalog::ClampId(Account ? Account->GetSkinColorIndex() : 1);
	RefreshSkinLabel();
	RefreshSkinColorLabel();
	RefreshBodyProportionLabels();
	RefreshPoseLabels();
}

void UMyBondageLifeWardrobeWidget::OpenBodyPresets()
{
	OpenPresets(false);
}

void UMyBondageLifeWardrobeWidget::OpenOutfitPresets()
{
	OpenPresets(true);
}

void UMyBondageLifeWardrobeWidget::OpenPresets(bool bOutfit)
{
	if (bFriendMode || !IsPanelOpen() || BodyPresetMenu)
	{
		return;
	}

	TFunction<bool()> AreHandsRestrained;
	if (bOutfit)
	{
		AreHandsRestrained = [WeakThis = TWeakObjectPtr<UMyBondageLifeWardrobeWidget>(this)]()
		{
			const UMyBondageLifeWardrobeWidget* Self = WeakThis.Get();
			return !Self || Self->IsLocalHandsRestrained();
		};
	}
	BodyPresetMenu = NewObject<UMyBondageLifeBodyPresetMenu>(this);
	if (!BodyPresetMenu->Open(GetOwningPlayer(), [WeakThis = TWeakObjectPtr<UMyBondageLifeWardrobeWidget>(this)]()
	{
		if (UMyBondageLifeWardrobeWidget* Self = WeakThis.Get())
		{
			Self->BodyPresetMenu = nullptr;
			if (Self->PanelBorder)
			{
				Self->PanelBorder->SetIsEnabled(true);
			}
		}
	}, MoveTemp(AreHandsRestrained)))
	{
		BodyPresetMenu = nullptr;
		return;
	}
	PanelBorder->SetIsEnabled(false);
}

void UMyBondageLifeWardrobeWidget::SelectTab(int32 TabIndex)
{
	LogAllTexts();

	// Somebody else's wardrobe has no body page.
	if (bFriendMode && TabIndex == 0)
	{
		// Somebody else's wardrobe has no body page: ignore the click entirely.
		return;
	}

	if (TabIndex != 2)
	{
		CloseLockUnlock();
		PendingViewedSlot = INDEX_NONE;
	}

	// 0 body, 1 appearance, 2 restraint.
	if (BodyPage)
	{
		BodyPage->SetVisibility(TabIndex == 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (AppearancePage)
	{
		AppearancePage->SetVisibility(TabIndex == 1 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (RestraintPage)
	{
		RestraintPage->SetVisibility(TabIndex == 2 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	const FLinearColor ActiveColor(0.05f, 0.05f, 0.05f);
	const FLinearColor InactiveColor(0.55f, 0.55f, 0.58f);

	if (BodyTabLabel) { BodyTabLabel->SetColorAndOpacity(FSlateColor(TabIndex == 0 ? ActiveColor : InactiveColor)); }
	if (AppearanceTabLabel) { AppearanceTabLabel->SetColorAndOpacity(FSlateColor(TabIndex == 1 ? ActiveColor : InactiveColor)); }
	if (RestraintTabLabel) { RestraintTabLabel->SetColorAndOpacity(FSlateColor(TabIndex == 2 ? ActiveColor : InactiveColor)); }
}

void UMyBondageLifeWardrobeWidget::RefreshHeightLabel()
{
	if (!HeightValueLabel)
	{
		return;
	}

	HeightIndex = FMath::Clamp(HeightIndex, 0, HeightPresetCount - 1);
	HeightValueLabel->SetText(FText::FromString(HeightLabels[HeightIndex]));

	RefreshArrowStates();
}

void UMyBondageLifeWardrobeWidget::StepHeight(int32 Delta)
{
	const int32 NewIndex = FMath::Clamp(HeightIndex + Delta, 0, HeightPresetCount - 1);
	if (NewIndex == HeightIndex)
	{
		return;
	}

	HeightIndex = NewIndex;
	RefreshHeightLabel();
	RefreshArrowStates();

	// Persist first; the controller applies the new scale when the service confirms.
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->RequestUpdateHeight(HeightPresets[HeightIndex]);
		}
	}
}

float UMyBondageLifeWardrobeWidget::GetDisplayedHeightScale() const
{
	return HeightPresets[FMath::Clamp(HeightIndex, 0, HeightPresetCount - 1)];
}

void UMyBondageLifeWardrobeWidget::SetPanelOpen(bool bOpen)
{
	if (bHiddenForBondage)
	{
		// Hidden for a timed restraint application: the panel must come back
		// afterwards with its previous tab / friend / picker state intact.
		return;
	}

	if (IsPanelOpen() == bOpen)
	{
		return;
	}

	if (ShowCanvas)
	{
		ShowCanvas->SetVisibility(bOpen ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (!bOpen)
	{
		SetCharacterPreviewActive(false);
	}

	if (PanelBorder)
	{
		PanelBorder->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);

		if (!bOpen)
		{
			ResetToOwnMode();
			// 关闭衣柜时一并关闭所有二级/三级面板（调色板、选择器、上锁菜单等）。
			while (CloseTopPopup()) {}
		}
	}

	if (bOpen)
	{
		// Opening the panel normally means "my wardrobe"; OpenFriendWardrobe sets the
		// pending flag right before opening (EnterFriendMode already ran).
		if (!bPendingFriendOpen)
		{
			ResetToOwnMode();
		}
		bPendingFriendOpen = false;

		SelectTab(bFriendMode ? 2 : 0);
		if (!bFriendMode)
		{
			RefreshOwnOutfitPage();
		}
		RefreshHeightLabel();
		RefreshRestraintSlots();
		RefreshAutoCancelAllOutfitButton();
		CloseRestraintPicker();
		CharacterPreviewOrbitYaw = 8.0f;
		SetCharacterPreviewActive(true);
	}

	OnPanelOpenChanged.Broadcast(bOpen);
}

void UMyBondageLifeWardrobeWidget::SetPanelHiddenForBondage(bool bHidden)
{
	if (bHidden)
	{
		if (bHiddenForBondage || !IsPanelOpen())
		{
			return;
		}
		bHiddenForBondage = true;
		SavedVisibilityForBondage = GetVisibility();
		SetCharacterPreviewActive(false);
		SetVisibility(ESlateVisibility::Hidden);
		OnPanelOpenChanged.Broadcast(false);
		return;
	}

	if (!bHiddenForBondage)
	{
		return;
	}
	bHiddenForBondage = false;
	SetVisibility(SavedVisibilityForBondage);
	SetCharacterPreviewActive(IsPanelOpen());
	// Back from the wear/cancel flow: don't leave the restraint picker covering the wardrobe.
	CloseRestraintPicker();
	OnPanelOpenChanged.Broadcast(IsPanelOpen());
}

void UMyBondageLifeWardrobeWidget::TogglePanel()
{
	SetPanelOpen(!IsPanelOpen());
}

bool UMyBondageLifeWardrobeWidget::IsPanelOpen() const
{
	return PanelBorder && PanelBorder->GetVisibility() == ESlateVisibility::Visible;
}

void UMyBondageLifeWardrobeWidget::HandleOpenButtonClicked()
{
	SetPanelOpen(true);
}

void UMyBondageLifeWardrobeWidget::HandleCloseButtonClicked()
{
	SetPanelOpen(false);
}

void UMyBondageLifeWardrobeWidget::HandleBodyTabClicked()
{
	SelectTab(0);
}

void UMyBondageLifeWardrobeWidget::HandleAppearanceTabClicked()
{
	if (!bFriendMode)
	{
		RefreshOwnOutfitPage();
	}
	SelectTab(1);
}

void UMyBondageLifeWardrobeWidget::HandleRestraintTabClicked()
{
	SelectTab(2);
}

void UMyBondageLifeWardrobeWidget::HandleHeightDownClicked()
{
	StepHeight(-1);
}

void UMyBondageLifeWardrobeWidget::HandleHeightUpClicked()
{
	StepHeight(1);
}

void UMyBondageLifeWardrobeWidget::RefreshArrowStates()
{
	// The selector must not leave the allowed range: 0 = 娇小, 2 = 高大.
	const bool bCanGoDown = HeightIndex > 0;
	const bool bCanGoUp = HeightIndex < HeightPresetCount - 1;

	if (HeightDownButton)
	{
		HeightDownButton->SetIsEnabled(bCanGoDown);
	}
	if (HeightUpButton)
	{
		HeightUpButton->SetIsEnabled(bCanGoUp);
	}

	const FLinearColor EnabledColor(0.05f, 0.05f, 0.05f);
	const FLinearColor DisabledColor(0.72f, 0.72f, 0.74f);

	if (HeightDownLabel)
	{
		HeightDownLabel->SetColorAndOpacity(FSlateColor(bCanGoDown ? EnabledColor : DisabledColor));
	}
	if (HeightUpLabel)
	{
		HeightUpLabel->SetColorAndOpacity(FSlateColor(bCanGoUp ? EnabledColor : DisabledColor));
	}
}

void UMyBondageLifeWardrobeWidget::RefreshHairLabel()
{
	if (!HairValueLabel)
	{
		return;
	}

	HairId = FMyBondageLifeHairCatalog::ClampId(HairId);
	const FMyBondageLifeHairStyle* Style = FMyBondageLifeHairCatalog::FindStyle(HairId);
	const FString HairText = (Style && !Style->DisplayName.IsEmpty()) ? Style->DisplayName : FString::Printf(TEXT("%d \u53F7"), HairId);
	HairValueLabel->SetText(FText::FromString(HairText));

	RefreshHairArrowStates();
}

void UMyBondageLifeWardrobeWidget::RefreshHairArrowStates()
{
	const int32 NextId = FMyBondageLifeHairCatalog::StepId(HairId, 1);
	const int32 PrevId = FMyBondageLifeHairCatalog::StepId(HairId, -1);

	const bool bCanGoUp = NextId != HairId;
	const bool bCanGoDown = PrevId != HairId;

	if (HairDownButton)
	{
		HairDownButton->SetIsEnabled(bCanGoDown);
	}
	if (HairUpButton)
	{
		HairUpButton->SetIsEnabled(bCanGoUp);
	}

	const FLinearColor EnabledColor(0.05f, 0.05f, 0.05f);
	const FLinearColor DisabledColor(0.72f, 0.72f, 0.74f);

	if (HairDownLabel)
	{
		HairDownLabel->SetColorAndOpacity(FSlateColor(bCanGoDown ? EnabledColor : DisabledColor));
	}
	if (HairUpLabel)
	{
		HairUpLabel->SetColorAndOpacity(FSlateColor(bCanGoUp ? EnabledColor : DisabledColor));
	}
}

void UMyBondageLifeWardrobeWidget::StepHair(int32 Delta)
{
	const int32 NewId = FMyBondageLifeHairCatalog::StepId(HairId, Delta);
	if (NewId == HairId)
	{
		return;
	}

	HairId = NewId;
	RefreshHairLabel();

	// Persist first; the controller republishes the identity when the service answers.
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->RequestUpdateHair(HairId);
		}
	}
}

void UMyBondageLifeWardrobeWidget::HandleHairDownClicked()
{
	StepHair(-1);
}

void UMyBondageLifeWardrobeWidget::HandleHairUpClicked()
{
	StepHair(1);
}

// ---------------------------------------------------------------------------
// Restraint slots
// ---------------------------------------------------------------------------

void UMyBondageLifeWardrobeClickProxy::HandleClicked()
{
	if (!Owner)
	{
		return;
	}

	if (bClosePicker)
	{
		Owner->CloseRestraintPicker();
		Owner->CloseLockMenu();
		Owner->CloseLockInput();
		return;
	}

	if (bLockConfirm)
	{
		Owner->ConfirmLockInput();
		return;
	}

	if (bLockCancel)
	{
		// Same button is used by the lock menu and the parameter popup.
		Owner->CloseLockInput();
		Owner->CloseLockMenu();
		return;
	}

	if (bLockAction)
	{
		Owner->HandleLockAction();
		return;
	}

	if (bLockChoice)
	{
		// 2 and 5 need a duration, 4 needs a password: those open a small popup.
		if (LockType == 2 || LockType == 4 || LockType == 5)
		{
			Owner->OpenLockInput(LockType);
		}
		else if (UMyBondageLifeAccountSubsystem* Account = Owner->GetGameInstance()
			? Owner->GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
			: nullptr)
		{
			Owner->bClosePanelsOnNextChange = true;
			Owner->CloseLockMenu();
			Owner->PlayLockCue();
			if (Owner->IsFriendMode()) { Account->LockRestraintFor(Owner->GetFriendAccount(), Owner->PickerSlot, LockType, 0, FString()); } else { Account->LockRestraint(Owner->PickerSlot, LockType, 0, FString()); }
		}
		return;
	}

	if (bIsItemButton)
	{
		Owner->PickRestraintItem(ItemId);
	}
	else
	{
		Owner->OpenRestraintPicker(Slot);
	}
}

void UMyBondageLifeWardrobeWidget::BuildRestraintSlots()
{
	if (!RestraintPage)
	{
		return;
	}

	SlotButtons.Reset();

	// Optional designed container for the 12 cells.
	UCanvasPanel* SlotContainer = Cast<UCanvasPanel>(WidgetTree->FindWidget(TEXT("W_SlotContainer")));
	if (!SlotContainer)
	{
		SlotContainer = RestraintPage;
	}
	// Hint line under the slot grid.
	// Designed slot widget: the asset owns the 12 cells and the hint line.
	RestraintGrid = Cast<UMyBondageLifeRestraintSlotsWidget>(WidgetTree->FindWidget(TEXT("W_RestraintGrid")));
	if (RestraintGrid)
	{
		RestraintGrid->SetViewAccount(bFriendMode ? FriendAccount : FString());
		RestraintGrid->OnSlotClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleGridSlotClicked);
		RestraintGrid->OnColorRequested.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::OpenRestraintColorPicker);
		UE_LOG(LogMyBondageLife, Log, TEXT("Wardrobe: using the designed slot grid."));
	}

	// Designed picker widget (optional): owns the whole slot popup.
	RestraintPicker = Cast<UMyBondageLifeRestraintPickerWidget>(WidgetTree->FindWidget(TEXT("W_RestraintPicker")));
	if (RestraintPicker)
	{
		RestraintPicker->OnLockRequested.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandlePickerLockRequested);
		UE_LOG(LogMyBondageLife, Log, TEXT("Wardrobe: using the designed slot picker widget."));
	}

	// Designed lock menu (optional, third level).
	LockMenuWidget = Cast<UMyBondageLifeLockMenuWidget>(WidgetTree->FindWidget(TEXT("W_LockMenu")));
	if (LockMenuWidget)
	{
		LockMenuWidget->OnLockChosen.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleDesignedLockChosen);
		UE_LOG(LogMyBondageLife, Log, TEXT("Wardrobe: using the designed lock menu."));
	}

	// Designed duration / password popup (optional).
	LockInputWidget = Cast<UMyBondageLifeLockInputWidget>(WidgetTree->FindWidget(TEXT("W_LockInput")));
	if (LockInputWidget)
	{
		LockInputWidget->OnConfirmed.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleDesignedLockConfirmed);
		UE_LOG(LogMyBondageLife, Log, TEXT("Wardrobe: using the designed lock input."));
	}
	if (!RestraintGrid)
	{
	USizeBox* HintSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RestraintHint"));
	HintSize->SetWidthOverride(1000.0f);
	if (UCanvasPanelSlot* HintSlot = RestraintPage->AddChildToCanvas(HintSize))
	{
		HintSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		HintSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		HintSlot->SetPosition(FVector2D(56.0f, 650.0f));
		HintSlot->SetAutoSize(true);
	}

	UTextBlock* HintText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	HintText->SetText(FText::FromString(TEXT("\u624B\u81C2\u5931\u53BB\u81EA\u7531\u72B6\u6001\u4E0B\u65E0\u6CD5\u7ED9\u522B\u4EBA\u6DFB\u52A0\u62D8\u675F\uFF0C\u4E14\u53EA\u80FD\u7531\u652F\u914D\u8005\u7ED9\u5176\u4F59\u89D2\u8272\u914D\u7F6E\u62D8\u675F\uFF0C\u6216\u8005\u7531\u8F6C\u6362\u8005\u7ED9\u8F6C\u6362\u8005\u3001\u81E3\u670D\u8005\u3001\u5974\u96B6\u53D1\u8D77\u62D8\u675F")));
	HintText->SetAutoWrapText(true);
	HintText->SetColorAndOpacity(FSlateColor(FLinearColor(0.4f, 0.4f, 0.42f)));
	{
		FSlateFontInfo HintFont = HintText->GetFont();
		HintFont.Size = 16;
		HintFont.FontObject = MyBondageLifeUI::LoadUIFont();
		HintText->SetFont(HintFont);
	}
	HintSize->AddChild(HintText);

	SlotIcons.Reset();
	SlotLabels.Reset();
	SlotLockBadges.Reset();
	ClickProxies.Reset();

	// 4 columns x 3 rows, filled column by column to match the enum order.
	for (int32 SlotIndex = 0; SlotIndex < FMyBondageLifeRestraintCatalog::SlotCount; ++SlotIndex)
	{
		const int32 ColIndex = SlotIndex / 3;
		const int32 Row = SlotIndex % 3;

		USizeBox* CellSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		CellSize->SetWidthOverride(130.0f);
		CellSize->SetHeightOverride(152.0f);

		if (UCanvasPanelSlot* CellSlot = SlotContainer->AddChildToCanvas(CellSize))
		{
			CellSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			CellSlot->SetAlignment(FVector2D(0.0f, 0.0f));
			// Start below the tab row (tabs sit at y=116 in the panel canvas).
			CellSlot->SetPosition(FVector2D(56.0f + ColIndex * 150.0f, 124.0f + Row * 170.0f));
			CellSlot->SetAutoSize(true);
		}

		UButton* SlotButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		UOverlay* CellOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		CellSize->AddChild(CellOverlay);
		CellOverlay->AddChildToOverlay(SlotButton);
		SlotButtons.Add(SlotButton);

		// Corner lock badge (decorative, never blocks the click).
		UImage* LockBadge = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		LockBadge->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UOverlaySlot* BadgeSlot = CellOverlay->AddChildToOverlay(LockBadge))
		{
			BadgeSlot->SetHorizontalAlignment(HAlign_Right);
			BadgeSlot->SetVerticalAlignment(VAlign_Top);
		}
		SlotLockBadges.Add(LockBadge);

		UMyBondageLifeWardrobeClickProxy* Proxy = NewObject<UMyBondageLifeWardrobeClickProxy>(this);
		Proxy->Owner = this;
		Proxy->Slot = SlotIndex;
		Proxy->bIsItemButton = false;
		ClickProxies.Add(Proxy);
		SlotButton->OnClicked.AddDynamic(Proxy, &UMyBondageLifeWardrobeClickProxy::HandleClicked);

		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		SlotButton->AddChild(Column);

		USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		IconSize->SetWidthOverride(130.0f);
		IconSize->SetHeightOverride(130.0f);
		if (UVerticalBoxSlot* IconSlot = Column->AddChildToVerticalBox(IconSize))
		{
			IconSlot->SetHorizontalAlignment(HAlign_Center);
		}

		UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		IconSize->AddChild(Icon);
		SlotIcons.Add(Icon);

		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Label->SetText(FText::FromString(FMyBondageLifeRestraintCatalog::GetSlotName(SlotIndex)));
		Label->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
		Label->SetJustification(ETextJustify::Center);
		{
			FSlateFontInfo LabelFont = Label->GetFont();
			LabelFont.Size = 16;
			LabelFont.FontObject = MyBondageLifeUI::LoadUIFont();
			Label->SetFont(LabelFont);
		}
		if (UVerticalBoxSlot* LabelSlot = Column->AddChildToVerticalBox(Label))
		{
			LabelSlot->SetHorizontalAlignment(HAlign_Center);
			LabelSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
		}
		SlotLabels.Add(Label);
	}

	}

	// A designed picker (W_Picker) wins; otherwise build the default one.
	if (!TryAdoptPicker())
	{
	// --------------------------------------------------------- picker menu
	// A dim overlay with a centred box: the old inline strip sat under the grid and
	// was hard to use.
	PickerBackdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RestraintPicker"));
	PickerBackdrop->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.45f));
	PickerBackdrop->SetHorizontalAlignment(HAlign_Center);
	PickerBackdrop->SetVerticalAlignment(VAlign_Center);
	if (UCanvasPanelSlot* PickerBoxSlot = RestraintPage->AddChildToCanvas(PickerBackdrop))
	{
		PickerBoxSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		PickerBoxSlot->SetOffsets(FMargin(0.0f));
		PickerBoxSlot->SetZOrder(20);
	}
	PickerBackdrop->SetVisibility(ESlateVisibility::Collapsed);

	UBorder* PickerBox = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	PickerBox->SetBrushColor(FLinearColor(1.0f, 1.0f, 1.0f, 1.0f));
	PickerBox->SetPadding(FMargin(28.0f, 22.0f));
	PickerBackdrop->AddChild(PickerBox);

	UVerticalBox* PickerColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	PickerBox->AddChild(PickerColumn);

	PickerTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	PickerTitle->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	{
		FSlateFontInfo TitleFont = PickerTitle->GetFont();
		TitleFont.Size = 22;
		TitleFont.FontObject = MyBondageLifeUI::LoadUIFont();
		PickerTitle->SetFont(TitleFont);
	}
	if (UVerticalBoxSlot* TitleSlot = PickerColumn->AddChildToVerticalBox(PickerTitle))
	{
		TitleSlot->SetHorizontalAlignment(HAlign_Center);
		TitleSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
	}

	PickerGrid = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
	if (UVerticalBoxSlot* GridSlot = PickerColumn->AddChildToVerticalBox(PickerGrid))
	{
		GridSlot->SetHorizontalAlignment(HAlign_Center);
	}
	PickerGrid->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// "上锁 / 开锁" action, always present; its text and enabled state follow the slot.
	USizeBox* LockActionSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	LockActionSize->SetWidthOverride(180.0f);
	LockActionSize->SetHeightOverride(56.0f);
	if (UVerticalBoxSlot* ActionSlot = PickerColumn->AddChildToVerticalBox(LockActionSize))
	{
		ActionSlot->SetHorizontalAlignment(HAlign_Center);
		ActionSlot->SetPadding(FMargin(0.0f, 14.0f, 0.0f, 0.0f));
	}

	LockActionButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	LockActionSize->AddChild(LockActionButton);

	UMyBondageLifeWardrobeClickProxy* ActionProxy = NewObject<UMyBondageLifeWardrobeClickProxy>(this);
	ActionProxy->Owner = this;
	ActionProxy->bLockAction = true;
	ClickProxies.Add(ActionProxy);
	LockActionButton->OnClicked.AddDynamic(ActionProxy, &UMyBondageLifeWardrobeClickProxy::HandleClicked);

	LockActionLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	LockActionLabel->SetJustification(ETextJustify::Center);
	LockActionLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	{
		FSlateFontInfo ActionFont = LockActionLabel->GetFont();
		ActionFont.Size = 20;
		ActionFont.FontObject = MyBondageLifeUI::LoadUIFont();
		LockActionLabel->SetFont(ActionFont);
	}
	LockActionButton->AddChild(LockActionLabel);
	// Always available, even when the slot has no candidates at all.
	USizeBox* CancelSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	CancelSize->SetWidthOverride(140.0f);
	CancelSize->SetHeightOverride(56.0f);
	if (UVerticalBoxSlot* CancelSlot = PickerColumn->AddChildToVerticalBox(CancelSize))
	{
		CancelSlot->SetHorizontalAlignment(HAlign_Center);
		CancelSlot->SetPadding(FMargin(0.0f, 14.0f, 0.0f, 0.0f));
	}

	UButton* CancelButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	CancelSize->AddChild(CancelButton);

	UMyBondageLifeWardrobeClickProxy* CancelProxy = NewObject<UMyBondageLifeWardrobeClickProxy>(this);
	CancelProxy->Owner = this;
	CancelProxy->bClosePicker = true;
	ClickProxies.Add(CancelProxy);
	CancelButton->OnClicked.AddDynamic(CancelProxy, &UMyBondageLifeWardrobeClickProxy::HandleClicked);

	UTextBlock* CancelLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	CancelLabel->SetText(FText::FromString(TEXT("\u53D6\u6D88")));
	CancelLabel->SetJustification(ETextJustify::Center);
	CancelLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
	{
		FSlateFontInfo CancelFont = CancelLabel->GetFont();
		CancelFont.Size = 20;
		CancelFont.FontObject = MyBondageLifeUI::LoadUIFont();
		CancelLabel->SetFont(CancelFont);
	}
	CancelButton->AddChild(CancelLabel);
	}
}

void UMyBondageLifeWardrobeWidget::RefreshRestraintSlots()
{
	// A designed grid owns the slots: just forward the refresh.
	if (RestraintGrid)
	{
		RestraintGrid->SetViewAccount(bFriendMode ? FriendAccount : FString());
		RefreshLockActionButton();
		return;
	}

	RefreshLockBadges();
	RefreshLockActionButton();
	const UGameInstance* GameInstance = GetGameInstance();
	const UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;

	for (int32 SlotIndex = 0; SlotIndex < SlotButtons.Num(); ++SlotIndex)
	{
		const FString ItemId = Account ? (bFriendMode ? Account->GetViewedRestraint(SlotIndex) : Account->GetEquippedRestraint(SlotIndex)) : FString();
		const bool bWorn = !ItemId.IsEmpty();

		if (SlotLabels.IsValidIndex(SlotIndex) && SlotLabels[SlotIndex])
		{
			SlotLabels[SlotIndex]->SetText(FText::FromString(
				bWorn ? FMyBondageLifeRestraintCatalog::GetDisplayName(FName(*ItemId))
				      : FMyBondageLifeRestraintCatalog::GetSlotName(SlotIndex)));
			SlotLabels[SlotIndex]->SetColorAndOpacity(FSlateColor(
				bWorn ? FLinearColor(0.45f, 0.2f, 0.6f) : FLinearColor(0.35f, 0.35f, 0.38f)));
		}

		if (SlotIcons.IsValidIndex(SlotIndex) && SlotIcons[SlotIndex])
		{
			// Clearing matters: an unequipped slot must drop the previous icon.
			UTexture2D* Icon = bWorn ? FMyBondageLifeRestraintCatalog::LoadIcon(FName(*ItemId)) : nullptr;
			if (Icon)
			{
				SlotIcons[SlotIndex]->SetBrushFromTexture(Icon, true);
			}
			else
			{
				SlotIcons[SlotIndex]->SetBrushFromTexture(FMyBondageLifeRestraintCatalog::LoadEmptySlotIcon(), true);
			}
		}
	}
}

void UMyBondageLifeWardrobeWidget::OpenRestraintPicker(int32 SlotIndex)
{
	UMyBondageLifeAccountSubsystem* WardrobeAccount = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!WardrobeAccount)
	{
		return;
	}

	if (bFriendMode)
	{
		// 查看不受限，但修改拘束需要权限；双手被拘束时同样不能改。
		if (IsLocalHandsRestrained())
		{
			NotifyBlockedByRestraint(TEXT("\uFF08\u62D8\u675F\u72B6\u6001\u4E0B\u65E0\u6CD5\u66F4\u6539\u4ED6\u4EBA\u62D8\u675F\uFF09"));
			return;
		}
		if (!WardrobeAccount->CanEditRestraintsOf(FriendAccount))
		{
			NotifyBlockedByRestraint(TEXT("\u6CA1\u6709\u6743\u9650\u4FEE\u6539\u5BF9\u65B9\u7684\u62D8\u675F\u3002"));
			return;
		}
	}

	if (bFriendMode && !WardrobeAccount->HasViewedRestraintsFor(FriendAccount))
	{
		PendingViewedSlot = SlotIndex;
		SyncViewedAccount();
		return;
	}

	if (GetLockForCurrentWardrobe(SlotIndex).LockType > 0)
	{
		OpenLockUnlock(SlotIndex);
		return;
	}

	CloseLockUnlock();
	if (bFriendMode)
	{
		const AMyBondageLifeCharacter* OwnPawn = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn());
		if (OwnPawn && OwnPawn->IsArmsRestrained())
		{
			return;
		}
	}
	if (RestraintPicker)
	{
		PickerSlot = SlotIndex;
		RestraintPicker->OpenForSlot(SlotIndex, bFriendMode ? FriendAccount : FString());
		RefreshLockActionButton();
		return;
	}

	if (!PickerBackdrop || !PickerGrid || !PickerTitle)
	{
		return;
	}

	PickerSlot = SlotIndex;

	if (bFriendMode)
	{
		// The owner may have changed things externally: re-read before showing state.
		if (UMyBondageLifeAccountSubsystem* RefreshAccount = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
		{
			RefreshAccount->RefreshRestraintsFor(FriendAccount);
		}
	}

	const UMyBondageLifeAccountSubsystem* LockAccount = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	const FMyBondageLifeRestraintLock SlotLock = LockAccount
		? (bFriendMode ? LockAccount->GetViewedLock(SlotIndex) : LockAccount->GetRestraintLock(SlotIndex))
		: FMyBondageLifeRestraintLock();
	const bool bSlotLocked = SlotLock.LockType > 0;
	PickerLockType = SlotLock.LockType;
	PickerLockExpiry = SlotLock.ExpiresAt;
	bPickerLockHasExpiry = SlotLock.bHasExpiry;

	PickerGrid->ClearChildren();
	ClickProxies.RemoveAll([](const TObjectPtr<UMyBondageLifeWardrobeClickProxy>& Proxy)
	{
		return Proxy && Proxy->bIsItemButton;
	});

	{
		FString Title = FMyBondageLifeRestraintCatalog::GetSlotName(SlotIndex);
		if (bSlotLocked)
		{
			static const TCHAR* LockNames[] = { TEXT(""), TEXT("\u4E3B\u4EBA\u9501"), TEXT("\u4E3B\u4EBA\u8BA1\u65F6\u9501"),
				TEXT("\u666E\u901A\u6302\u9501"), TEXT("\u5BC6\u7801\u9501"), TEXT("\u8BA1\u65F6\u9501"), TEXT("\u604B\u4EBA\u9501") };
			const int32 LockIndex = FMath::Clamp(SlotLock.LockType, 0, 6);
		}
		else
		{
			Title += TEXT(" \uFF1A\u9009\u62E9\u62D8\u675F");
		}
		PickerTitle->SetText(FText::FromString(Title));
	}

	const TArray<const FMyBondageLifeRestraintItem*> Items = FMyBondageLifeRestraintCatalog::GetItemsForSlot(SlotIndex);

	int32 Index = 0;
	for (const FMyBondageLifeRestraintItem* Item : Items)
	{
		// A locked slot cannot be changed, so no candidates are listed.
		if (bSlotLocked)
		{
			break;
		}
		const int32 ColIndex = Index % 4;
		const int32 RowIndex = Index / 4;
		++Index;

		USizeBox* ItemSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		ItemSize->SetWidthOverride(150.0f);
		ItemSize->SetHeightOverride(190.0f);
		if (UCanvasPanelSlot* ItemSlot = PickerGrid->AddChildToCanvas(ItemSize))
		{
			ItemSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			ItemSlot->SetAlignment(FVector2D(0.0f, 0.0f));
			ItemSlot->SetPosition(FVector2D(ColIndex * 170.0f, RowIndex * 200.0f));
			ItemSlot->SetAutoSize(true);
		}

		UButton* ItemButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		ItemSize->AddChild(ItemButton);

		UMyBondageLifeWardrobeClickProxy* Proxy = NewObject<UMyBondageLifeWardrobeClickProxy>(this);
		Proxy->Owner = this;
		Proxy->Slot = SlotIndex;
		Proxy->ItemId = Item->ItemId;
		Proxy->bIsItemButton = true;
		ClickProxies.Add(Proxy);
		ItemButton->OnClicked.AddDynamic(Proxy, &UMyBondageLifeWardrobeClickProxy::HandleClicked);

		UVerticalBox* ItemColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		ItemButton->AddChild(ItemColumn);

		USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		IconSize->SetWidthOverride(130.0f);
		IconSize->SetHeightOverride(130.0f);
		if (UVerticalBoxSlot* IconSlot = ItemColumn->AddChildToVerticalBox(IconSize))
		{
			IconSlot->SetHorizontalAlignment(HAlign_Center);
		}

		UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		if (UTexture2D* Texture = Item->Icon.LoadSynchronous())
		{
			Icon->SetBrushFromTexture(Texture, true);
		}
		IconSize->AddChild(Icon);

		UTextBlock* NameLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		NameLabel->SetText(FText::FromString(FMyBondageLifeRestraintCatalog::GetDisplayName(Item->ItemId)));
		NameLabel->SetJustification(ETextJustify::Center);
		NameLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
		{
			FSlateFontInfo NameFont = NameLabel->GetFont();
			NameFont.Size = 16;
			NameFont.FontObject = MyBondageLifeUI::LoadUIFont();
			NameLabel->SetFont(NameFont);
		}
		if (UVerticalBoxSlot* NameSlot = ItemColumn->AddChildToVerticalBox(NameLabel))
		{
			NameSlot->SetHorizontalAlignment(HAlign_Center);
			NameSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
		}
	}

	// "脱下" button when the slot already holds something.
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		if (const UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			if (!bSlotLocked && !(bFriendMode ? Account->GetViewedRestraint(SlotIndex) : Account->GetEquippedRestraint(SlotIndex)).IsEmpty())
			{
				USizeBox* RemoveSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
				RemoveSize->SetWidthOverride(140.0f);
				RemoveSize->SetHeightOverride(60.0f);
				if (UCanvasPanelSlot* RemoveSlot = PickerGrid->AddChildToCanvas(RemoveSize))
				{
					RemoveSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
					RemoveSlot->SetAlignment(FVector2D(0.0f, 0.0f));
					RemoveSlot->SetPosition(FVector2D(0.0f, 410.0f));
					RemoveSlot->SetAutoSize(true);
				}

				UButton* RemoveButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
				RemoveSize->AddChild(RemoveButton);

				UMyBondageLifeWardrobeClickProxy* Proxy = NewObject<UMyBondageLifeWardrobeClickProxy>(this);
				Proxy->Owner = this;
				Proxy->Slot = SlotIndex;
				Proxy->ItemId = NAME_None;
				Proxy->bIsItemButton = true;
				ClickProxies.Add(Proxy);
				RemoveButton->OnClicked.AddDynamic(Proxy, &UMyBondageLifeWardrobeClickProxy::HandleClicked);

				UTextBlock* RemoveLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
				RemoveLabel->SetText(FText::FromString(TEXT("\u8131\u4E0B")));
				RemoveLabel->SetJustification(ETextJustify::Center);
				RemoveLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
				RemoveButton->AddChild(RemoveLabel);
			}
		}
	}

	CloseLockMenu();
	CloseLockInput();
	RefreshLockActionButton();

	if (bPickerLockHasExpiry)
	{
		UpdateLockCountdown();
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(LockCountdownTimer, this,
				&UMyBondageLifeWardrobeWidget::UpdateLockCountdown, 1.0f, true);
		}
	}
	else
	{
		StopLockCountdown();
	}

	PickerBackdrop->SetVisibility(ESlateVisibility::Visible);
	PickerGrid->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	PickerTitle->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UMyBondageLifeWardrobeWidget::ResetToOwnMode()
{
	if (OutfitPicker) { OutfitPicker->ClosePicker(); }
	if (HandItemPicker) { HandItemPicker->ClosePicker(); }
	CloseLockUnlock();
	PendingViewedSlot = INDEX_NONE;
	if (UWorld* StopWorld = GetWorld())
	{
		StopWorld->GetTimerManager().ClearTimer(ViewedSyncTimer);
	}

	bFriendMode = false;
	bPendingFriendOpen = false;
	FriendAccount.Reset();
	if (OutfitSlots)
	{
		OutfitSlots->SetViewAccount(FString());
	}
	RefreshRestraintSlots();
	RefreshLockBadges();
	RefreshLockActionButton();
	RefreshAutoCancelAllOutfitButton();
	CharacterPreviewOrbitYaw = 8.0f;
	RefreshCharacterPreviewTarget();
}

void UMyBondageLifeWardrobeWidget::CloseRestraintPicker()
{
	if (RestraintPicker)
	{
		RestraintPicker->ClosePicker();
	}

	StopLockCountdown();
	if (PickerBackdrop)
	{
		PickerBackdrop->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (PickerGrid)
	{
		PickerGrid->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (PickerTitle)
	{
		PickerTitle->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UMyBondageLifeWardrobeWidget::PickRestraintItem(FName ItemId)
{
	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	if (ItemId.IsNone())
	{
		// 自己解除自己的拘束：先进行挣扎 QTE。
		if (!bFriendMode)
		{
			if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
			{
				if (PC->TryStartStruggleFromSlot(PickerSlot))
				{
					return;
				}
			}
		}

		bClosePanelsOnNextChange = true;
		if (AMyBondageLifePlayerController* LockPC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
		{
			if (!LockPC->CanRemoveRestraintFromSlot(bFriendMode ? FriendAccount : FString(), PickerSlot))
			{
				return;
			}
		}
		if (bFriendMode) { Account->UnequipRestraintFor(FriendAccount, PickerSlot); } else { Account->UnequipRestraint(PickerSlot); }
		if (!bFriendMode)
		{
			Account->ClearRestraintColors(PickerSlot);
			if (AMyBondageLifeCharacter* Char = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn())) { Char->ClearRestraintColorsForUI(PickerSlot); }
		}
	}
	else
	{
		if (AMyBondageLifePlayerController* CheckPC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
		{
			if (!CheckPC->CanEquipRestraintFor(bFriendMode ? FriendAccount : FString(), ItemId))
			{
				return;
			}
		}

		// 有 WearTime 的拘束：进入穿戴进度流程（关衣柜、锁移动、播放蒙太奇）。
		const FMyBondageLifeRestraintItem* PickedItem = FMyBondageLifeRestraintCatalog::Find(ItemId);
		const float WearTime = PickedItem ? PickedItem->WearTime : 0.0f;
		UE_LOG(LogMyBondageLife, Log, TEXT("Bondage: pick item=%s found=%d wearTime=%.2f friendMode=%d"),
		*ItemId.ToString(), PickedItem ? 1 : 0, WearTime, bFriendMode ? 1 : 0);

		if (WearTime > 0.0f)
		{
			if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
			{
				// 同一房间内查找目标角色（好友模式）或自己。
				AMyBondageLifeCharacter* Binder = Cast<AMyBondageLifeCharacter>(PC->GetPawn());
				AMyBondageLifeCharacter* Target = Binder;
				bool bSelfTarget = true;

				if (bFriendMode && !FriendAccount.IsEmpty())
				{
					for (TActorIterator<AMyBondageLifeCharacter> It(GetWorld()); It; ++It)
					{
						AMyBondageLifeCharacter* Candidate = *It;
						if (Candidate && Candidate != Binder
							&& Candidate->GetAccountName().Equals(FriendAccount, ESearchCase::IgnoreCase))
						{
							Target = Candidate;
							bSelfTarget = false;
							break;
						}
					}
				}

				if (Binder && Target)
				{
					PC->StartBondageWear(PickerSlot, ItemId, Target, WearTime, bSelfTarget, bFriendMode ? FriendAccount : FString());
					return;
				}
			}
		}


		bClosePanelsOnNextChange = true;
		if (bFriendMode) { Account->EquipRestraintFor(FriendAccount, PickerSlot, ItemId.ToString()); } else { Account->EquipRestraint(PickerSlot, ItemId.ToString()); }
	}

	CloseRestraintPicker();
	RefreshRestraintSlots();
}

// ---------------------------------------------------------------------------
// Restraint locks
// ---------------------------------------------------------------------------

namespace
{
	const TCHAR* LockIconPath(int32 LockType)
	{
		switch (LockType)
		{
		case 1: return TEXT("/Game/2DAssest/UI/MasterLock.MasterLock");
		case 2: return TEXT("/Game/2DAssest/UI/MasterTimeLock.MasterTimeLock");
		case 3: return TEXT("/Game/2DAssest/UI/NormalLock.NormalLock");
		case 4: return TEXT("/Game/2DAssest/UI/PasswordLock.PasswordLock");
		case 5: return TEXT("/Game/2DAssest/UI/TimePadLock.TimePadLock");
		case 6: return TEXT("/Game/2DAssest/UI/LoversLock.LoversLock");
		default: return nullptr;
		}
	}

	FText LockTitle(int32 LockType)
	{
		switch (LockType)
		{
		case 1: return FText::FromString(TEXT("\u4E3B\u4EBA\u9501"));
		case 2: return FText::FromString(TEXT("\u4E3B\u4EBA\u8BA1\u65F6\u9501"));
		case 3: return FText::FromString(TEXT("\u666E\u901A\u6302\u9501"));
		case 4: return FText::FromString(TEXT("\u5BC6\u7801\u9501"));
		case 5: return FText::FromString(TEXT("\u8BA1\u65F6\u9501"));
		case 6: return FText::FromString(TEXT("\u604B\u4EBA\u9501"));
		default: return FText::GetEmpty();
		}
	}

	FText LockTooltip(int32 LockType)
	{
		switch (LockType)
		{
		case 1:
			return FText::FromString(TEXT("\u4E3B\u4EBA\u9501\uFF1A\u53EA\u80FD\u7531\u4E3B\u4EBA\u7ED9\u5176\u5974\u96B6/\u4E34\u65F6\u5974\u96B6\u4F7F\u7528\uFF0C\u81EA\u5DF1\u65E0\u6CD5\u5BF9\u81EA\u5DF1\u4F7F\u7528\u3002\u4E0A\u9501\u540E\u6CA1\u6709\u65F6\u9650\uFF0C\u76F4\u5230\u4E3B\u4EBA\u53D6\u4E0B\u3002"));
		case 2:
			return FText::FromString(TEXT("\u4E3B\u4EBA\u8BA1\u65F6\u9501\uFF1A\u53EA\u80FD\u7531\u4E3B\u4EBA\u7ED9\u5176\u5974\u96B6/\u4E34\u65F6\u5974\u96B6\u4F7F\u7528\u3002\u4E0A\u9501\u65F6\u8BBE\u5B9A\u65F6\u95F4\uFF08\u6700\u591A 30 \u5929\uFF09\uFF0C\u4E3B\u4EBA\u4E5F\u53EF\u4EE5\u63D0\u524D\u53D6\u4E0B\u3002"));
		case 3:
			return FText::FromString(TEXT("\u666E\u901A\u6302\u9501\uFF1A\u652F\u914D\u8005\u53EF\u7ED9\u4EFB\u610F\u4F4D\u7F6E\u66F4\u4F4E\u7684\u597D\u53CB\u4F7F\u7528\uFF0C\u8F6C\u6362\u8005\u4E4B\u95F4\u4E5F\u53EF\u3002\u65E0\u65F6\u9650\uFF0C\u9664\u88AB\u9501\u8005\u5916\u4EFB\u4F55\u4EBA\u90FD\u53EF\u53D6\u4E0B\u3002"));
		case 4:
			return FText::FromString(TEXT("\u5BC6\u7801\u9501\uFF1A\u652F\u914D\u8005\u53EF\u7ED9\u4F4E\u4F4D\u597D\u53CB\u4F7F\u7528\uFF0C\u8F6C\u6362\u8005\u4E4B\u95F4\u4E5F\u53EF\u3002\u65E0\u65F6\u9650\uFF0C\u77E5\u9053 4~8 \u4F4D\u5BC6\u7801\u7684\u4EFB\u4F55\u4EBA\u90FD\u53EF\u53D6\u4E0B\u3002"));
		case 5:
			return FText::FromString(TEXT("\u8BA1\u65F6\u9501\uFF1A\u652F\u914D\u8005\u53EF\u7ED9\u4F4E\u4F4D\u597D\u53CB\u4F7F\u7528\uFF0C\u4E5F\u53EF\u5BF9\u81EA\u5DF1\u4F7F\u7528\u3002\u8BA1\u65F6\u5F00\u59CB\u540E\u65E0\u4EBA\u53EF\u53D6\u4E0B\uFF1B\u81EA\u9501\u6700\u591A 24 \u5C0F\u65F6\uFF0C\u4ED6\u4EBA\u4E0A\u9501\u6700\u591A 7 \u5929\u3002"));
		default:
			return FText::GetEmpty();
		}
	}

	/** "HH:MM:SS" (or plain seconds) -> seconds. */
	int32 ParseDuration(const FString& Text)
	{
		TArray<FString> Parts;
		Text.TrimStartAndEnd().ParseIntoArray(Parts, TEXT(":"), true);
		if (Parts.Num() == 0)
		{
			return 0;
		}

		if (Parts.Num() == 1)
		{
			return FCString::Atoi(*Parts[0]);
		}

		int32 Seconds = 0;
		int32 Multipliers[3] = { 3600, 60, 1 };
		const int32 Offset = 3 - FMath::Min(Parts.Num(), 3);
		for (int32 Index = 0; Index < Parts.Num() && Index < 3; ++Index)
		{
			Seconds += FCString::Atoi(*Parts[Index]) * Multipliers[Offset + Index];
		}
		return Seconds;
	}
}

FMyBondageLifeRestraintLock UMyBondageLifeWardrobeWidget::GetLockForCurrentWardrobe(int32 SlotIndex) const
{
	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account)
	{
		return {};
	}
	if (!bFriendMode)
	{
		return Account->GetRestraintLock(SlotIndex);
	}
	return Account->HasViewedRestraintsFor(FriendAccount) ? Account->GetViewedLock(SlotIndex) : FMyBondageLifeRestraintLock();
}

bool UMyBondageLifeWardrobeWidget::CanUnlockFromWardrobe(const FMyBondageLifeRestraintLock& Lock) const
{
	const AMyBondageLifeCharacter* OwnPawn = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn());
	return Lock.bCanUnlock && (!bFriendMode || (!IsLocalHandsRestrained() && (!OwnPawn || !OwnPawn->IsArmsRestrained())));
}

void UMyBondageLifeWardrobeWidget::OpenLockUnlock(int32 SlotIndex)
{
	CloseLockUnlock();
	CloseRestraintPicker();
	CloseLockInput();
	CloseLockMenu();

	UClass* MenuClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_LockUnlock.WBP_LockUnlock_C"));
	APlayerController* Owner = GetOwningPlayer();
	if (!MenuClass || !Owner)
	{
		return;
	}

	UUserWidget* Menu = CreateWidget<UUserWidget>(Owner, MenuClass);
	UButton* Unlock = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("W_LockMenu_Unlock"))) : nullptr;
	UButton* Cancel = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("W_LockMenu_Cancel"))) : nullptr;
	if (!Unlock || !Cancel)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("WBP_LockUnlock needs the Unlock and Cancel buttons."));
		return;
	}

	LockUnlockWidget = Menu;
	LockUnlockSlot = SlotIndex;
	Unlock->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::UnlockFromMenu);
	Cancel->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::CloseLockUnlock);
	// Match the wardrobe's viewport layer so this Z-order takes precedence.
	Menu->AddToViewport(280);
	if (!Menu->IsInViewport())
	{
		CloseLockUnlock();
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(LockUnlockTimer, this, &UMyBondageLifeWardrobeWidget::UpdateLockUnlock, 0.25f, true);
	}
	UpdateLockUnlock();
}

void UMyBondageLifeWardrobeWidget::UpdateLockUnlock()
{
	if (!LockUnlockWidget)
	{
		return;
	}

	const FMyBondageLifeRestraintLock Lock = GetLockForCurrentWardrobe(LockUnlockSlot);
	if (Lock.LockType == 0)
	{
		CloseLockUnlock();
		return;
	}

	if (Lock.LockType != LockUnlockDisplayedType)
	{
		LockUnlockDisplayedType = Lock.LockType;
		if (UImage* Image = Cast<UImage>(LockUnlockWidget->GetWidgetFromName(TEXT("M_LockImage"))))
		{
			const TCHAR* Path = LockIconPath(Lock.LockType);
			Image->SetBrushFromTexture(Path ? LoadObject<UTexture2D>(nullptr, Path) : nullptr);
		}
		if (UTextBlock* Name = Cast<UTextBlock>(LockUnlockWidget->GetWidgetFromName(TEXT("M_LockName"))))
		{
			Name->SetText(LockTitle(Lock.LockType));
		}
	}

	LockUnlockWidget->GetWidgetFromName(TEXT("W_LockMenu_Unlock"))->SetIsEnabled(CanUnlockFromWardrobe(Lock));

	const bool bTimed = Lock.LockType == 2 || Lock.LockType == 5;
	const int64 Seconds = Lock.bHasExpiry
		? FMath::Max<int64>(0, FMath::CeilToInt64((Lock.ExpiresAt - FDateTime::UtcNow()).GetTotalSeconds())) : 0;
	if (UTextBlock* Remaining = Cast<UTextBlock>(LockUnlockWidget->GetWidgetFromName(TEXT("W_Lock_TimeRemain"))))
	{
		Remaining->SetVisibility(bTimed ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bTimed)
		{
			Remaining->SetText(FText::FromString(Lock.bHasExpiry
				? FString::Printf(TEXT("\u5269\u4F59\u65F6\u95F4 %02lld\u65F6%02lld\u5206%02lld\u79D2"), Seconds / 3600, (Seconds / 60) % 60, Seconds % 60)
				: FString(TEXT("\u5269\u4F59\u65F6\u95F4 --\u65F6--\u5206--\u79D2"))));
		}
	}

	if (bTimed && Lock.bHasExpiry && Seconds == 0)
	{
		if (!bRequestedExpiredLockRefresh)
		{
			bRequestedExpiredLockRefresh = true;
			if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>())
			{
				if (bFriendMode) { Account->RefreshRestraintsFor(FriendAccount); }
				else { Account->RefreshRestraints(); }
			}
		}
	}
	else
	{
		bRequestedExpiredLockRefresh = false;
	}
}

void UMyBondageLifeWardrobeWidget::UnlockFromMenu()
{
	const FMyBondageLifeRestraintLock Lock = GetLockForCurrentWardrobe(LockUnlockSlot);
	if (Lock.LockType > 0 && CanUnlockFromWardrobe(Lock))
	{
		PickerSlot = LockUnlockSlot;
		CloseLockUnlock();
		HandleLockAction();
	}
}

void UMyBondageLifeWardrobeWidget::CloseLockUnlock()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LockUnlockTimer);
	}
	if (LockUnlockWidget)
	{
		LockUnlockWidget->RemoveFromParent();
		LockUnlockWidget = nullptr;
	}
	LockUnlockSlot = INDEX_NONE;
	LockUnlockDisplayedType = 0;
	bRequestedExpiredLockRefresh = false;
}

void UMyBondageLifeWardrobeWidget::RefreshLockBadges()
{
	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;

	for (int32 SlotIndex = 0; SlotIndex < SlotLockBadges.Num(); ++SlotIndex)
	{
		UImage* Badge = SlotLockBadges[SlotIndex];
		if (!Badge)
		{
			continue;
		}

		const FMyBondageLifeRestraintLock Lock = Account
			? (bFriendMode ? Account->GetViewedLock(SlotIndex) : Account->GetRestraintLock(SlotIndex))
			: FMyBondageLifeRestraintLock();

		UTexture2D* Icon = Lock.LockType > 0
			? LoadObject<UTexture2D>(nullptr, LockIconPath(Lock.LockType))
			: nullptr;

		if (Icon)
		{
			Badge->SetBrushFromTexture(Icon, true);
			Badge->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			Badge->SetBrushFromTexture(FMyBondageLifeRestraintCatalog::LoadEmptySlotIcon(), true);
			Badge->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UMyBondageLifeWardrobeWidget::RefreshLockActionButton()
{
	if (!LockActionButton || !LockActionLabel)
	{
		return;
	}

	// An empty slot has nothing to lock, so the button is hidden entirely.
	const bool bHasItem = [this]() -> bool
	{
		UGameInstance* GameInstance = GetGameInstance();
		UMyBondageLifeAccountSubsystem* AccountSub = GameInstance ? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
		if (!AccountSub) { return false; }
		return !(bFriendMode ? AccountSub->GetViewedRestraint(PickerSlot) : AccountSub->GetEquippedRestraint(PickerSlot)).IsEmpty();
	}();

	LockActionButton->SetVisibility(bHasItem ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (!bHasItem)
	{
		return;
	}

	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	const FMyBondageLifeRestraintLock Lock = Account
		? (bFriendMode ? Account->GetViewedLock(PickerSlot) : Account->GetRestraintLock(PickerSlot))
		: FMyBondageLifeRestraintLock();

	if (Lock.LockType > 0)
	{
		LockActionLabel->SetText(FText::FromString(TEXT("\u5F00\u9501")));
		LockActionButton->SetIsEnabled(Lock.bCanUnlock);
		LockActionButton->SetToolTipText(FText::FromString(
			Lock.bCanUnlock ? FString() : Lock.UnlockReason));
	}
	else
	{
		LockActionLabel->SetText(FText::FromString(TEXT("\u4E0A\u9501")));
		LockActionButton->SetIsEnabled(true);
		LockActionButton->SetToolTipText(FText::GetEmpty());
	}
}

void UMyBondageLifeWardrobeWidget::HandleLockAction()
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Lock: no account subsystem, action ignored."));
		return;
	}

	const FMyBondageLifeRestraintLock Lock = (bFriendMode ? Account->GetViewedLock(PickerSlot) : Account->GetRestraintLock(PickerSlot));
	UE_LOG(LogMyBondageLife, Warning, TEXT("Lock: action slot=%d lockType=%d canUnlock=%d"),
		PickerSlot, Lock.LockType, Lock.bCanUnlock ? 1 : 0);
	if (Lock.LockType == 0)
	{
		OpenLockMenu();
		return;
	}

	if (!CanUnlockFromWardrobe(Lock))
	{
		return;
	}

	if (Lock.LockType == 4)
	{
		// Password locks need the password to open.
		OpenLockInput(104);
		return;
	}

	bClosePanelsOnNextChange = true;
	if (bFriendMode) { Account->UnlockRestraintFor(FriendAccount, PickerSlot, FString()); } else { Account->UnlockRestraint(PickerSlot, FString()); }
}

void UMyBondageLifeWardrobeWidget::OpenLockMenu()
{
	if (LockMenuWidget)
	{
		LockMenuWidget->OpenForSlot(PickerSlot);
		for (int32 LockType = 1; LockType <= 6; ++LockType)
		{
			LockMenuWidget->SetLockAvailable(LockType, IsLockTypeAllowed(LockType));
		}
		return;
	}
	if (!RestraintPage)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Lock: menu has no page."));
		return;
	}

	UE_LOG(LogMyBondageLife, Warning, TEXT("Lock: opening menu, created=%d"),
		LockMenuBackdrop ? 1 : 0);

	if (!LockMenuBackdrop)
	{
		LockMenuBackdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LockMenu"));
		LockMenuBackdrop->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.5f));
		LockMenuBackdrop->SetHorizontalAlignment(HAlign_Center);
		LockMenuBackdrop->SetVerticalAlignment(VAlign_Center);
		if (UCanvasPanelSlot* BackdropSlot = RestraintPage->AddChildToCanvas(LockMenuBackdrop))
		{
			BackdropSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
			BackdropSlot->SetOffsets(FMargin(0.0f));
			BackdropSlot->SetZOrder(40);
		}

		UBorder* Box = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Box->SetBrushColor(FLinearColor(1.0f, 1.0f, 1.0f, 1.0f));
		Box->SetPadding(FMargin(26.0f, 20.0f));
		LockMenuBackdrop->AddChild(Box);

		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Box->AddChild(Column);

		LockMenuTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		LockMenuTitle->SetText(FText::FromString(TEXT("\u9009\u62E9\u9501")));
		LockMenuTitle->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
		{
			FSlateFontInfo TitleFont = LockMenuTitle->GetFont();
			TitleFont.Size = 22;
			TitleFont.FontObject = MyBondageLifeUI::LoadUIFont();
			LockMenuTitle->SetFont(TitleFont);
		}
		if (UVerticalBoxSlot* TitleSlot = Column->AddChildToVerticalBox(LockMenuTitle))
		{
			TitleSlot->SetHorizontalAlignment(HAlign_Center);
			TitleSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
		}

		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Column->AddChildToVerticalBox(Row);

		for (int32 LockType = 1; LockType <= 6; ++LockType)
		{
			// One column per lock: icon on top, caption underneath.
			UVerticalBox* LockBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			if (UHorizontalBoxSlot* LockSlot = Row->AddChildToHorizontalBox(LockBox))
			{
				LockSlot->SetPadding(FMargin(6.0f));
			}

			USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			IconSize->SetWidthOverride(120.0f);
			IconSize->SetHeightOverride(120.0f);
			if (UVerticalBoxSlot* IconSlot = LockBox->AddChildToVerticalBox(IconSize))
			{
				IconSlot->SetHorizontalAlignment(HAlign_Center);
			}

			UButton* IconButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
			IconSize->AddChild(IconButton);
			IconButton->SetToolTipText(LockTooltip(LockType));

			UMyBondageLifeWardrobeClickProxy* Proxy = NewObject<UMyBondageLifeWardrobeClickProxy>(this);
			Proxy->Owner = this;
			Proxy->bLockChoice = true;
			Proxy->LockType = LockType;
			ClickProxies.Add(Proxy);
			IconButton->OnClicked.AddDynamic(Proxy, &UMyBondageLifeWardrobeClickProxy::HandleClicked);

			UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			if (UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, LockIconPath(LockType)))
			{
				Icon->SetBrushFromTexture(Texture, true);
			}
			IconButton->AddChild(Icon);

			// Only the locks the local player may actually use stay clickable.
			const bool bAllowed = IsLockTypeAllowed(LockType);
			IconButton->SetIsEnabled(bAllowed);
			Icon->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, bAllowed ? 1.0f : 0.3f));
			if (!bAllowed)
			{
				IconButton->SetToolTipText(FText::FromString(TEXT("\uFF08\u5F53\u524D\u8EAB\u4EFD\u4E0D\u53EF\u7528\uFF09")));
			}

			UTextBlock* Caption = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			Caption->SetText(LockTitle(LockType));
			Caption->SetJustification(ETextJustify::Center);
			Caption->SetColorAndOpacity(FSlateColor(FLinearColor(0.1f, 0.1f, 0.1f)));
			{
				FSlateFontInfo CaptionFont = Caption->GetFont();
				CaptionFont.Size = 15;
				CaptionFont.FontObject = MyBondageLifeUI::LoadUIFont();
				Caption->SetFont(CaptionFont);
			}
			if (UVerticalBoxSlot* CaptionSlot = LockBox->AddChildToVerticalBox(Caption))
			{
				CaptionSlot->SetHorizontalAlignment(HAlign_Center);
				CaptionSlot->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 0.0f));
			}
		}

		USizeBox* CancelSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		CancelSize->SetWidthOverride(160.0f);
		CancelSize->SetHeightOverride(52.0f);
		if (UVerticalBoxSlot* CancelSlot = Column->AddChildToVerticalBox(CancelSize))
		{
			CancelSlot->SetHorizontalAlignment(HAlign_Center);
			CancelSlot->SetPadding(FMargin(0.0f, 14.0f, 0.0f, 0.0f));
		}

		UButton* CancelButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		CancelSize->AddChild(CancelButton);

		UMyBondageLifeWardrobeClickProxy* CancelProxy = NewObject<UMyBondageLifeWardrobeClickProxy>(this);
		CancelProxy->Owner = this;
		CancelProxy->bLockCancel = true;
		ClickProxies.Add(CancelProxy);
		CancelButton->OnClicked.AddDynamic(CancelProxy, &UMyBondageLifeWardrobeClickProxy::HandleClicked);

		UTextBlock* CancelLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		CancelLabel->SetText(FText::FromString(TEXT("\u53D6\u6D88")));
		CancelLabel->SetJustification(ETextJustify::Center);
		CancelLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
		CancelButton->AddChild(CancelLabel);
	}

	LockMenuBackdrop->SetVisibility(ESlateVisibility::Visible);
}

void UMyBondageLifeWardrobeWidget::CloseLockMenu()
{
	if (LockMenuWidget)
	{
		LockMenuWidget->CloseMenu();
	}

	if (LockMenuBackdrop)
	{
		LockMenuBackdrop->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UMyBondageLifeWardrobeWidget::OpenLockInput(int32 InLockType)
{	if (LockInputWidget)
	{
		PendingLockType = InLockType;
		LockInputWidget->OpenFor(InLockType, PickerSlot);
		return;
	}
	if (!RestraintPage)
	{
		return;
	}

	PendingLockType = InLockType;

	if (!LockInputBackdrop)
	{
		LockInputBackdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LockInput"));
		LockInputBackdrop->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.6f));
		LockInputBackdrop->SetHorizontalAlignment(HAlign_Center);
		LockInputBackdrop->SetVerticalAlignment(VAlign_Center);
		if (UCanvasPanelSlot* BackdropSlot = RestraintPage->AddChildToCanvas(LockInputBackdrop))
		{
			BackdropSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
			BackdropSlot->SetOffsets(FMargin(0.0f));
			BackdropSlot->SetZOrder(50);
		}

		UBorder* Box = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Box->SetBrushColor(FLinearColor(1.0f, 1.0f, 1.0f, 1.0f));
		Box->SetPadding(FMargin(26.0f, 20.0f));
		LockInputBackdrop->AddChild(Box);

		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Box->AddChild(Column);

		LockInputTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		LockInputTitle->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
		if (UVerticalBoxSlot* TitleSlot = Column->AddChildToVerticalBox(LockInputTitle))
		{
			TitleSlot->SetHorizontalAlignment(HAlign_Center);
			TitleSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
		}

		LockInputHint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		LockInputHint->SetColorAndOpacity(FSlateColor(FLinearColor(0.35f, 0.35f, 0.35f)));
		if (UVerticalBoxSlot* HintSlot = Column->AddChildToVerticalBox(LockInputHint))
		{
			HintSlot->SetHorizontalAlignment(HAlign_Center);
			HintSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		}

		LockInputBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass());
		LockInputBox->SetHintText(FText::FromString(TEXT("HH:MM:SS")));
		if (UVerticalBoxSlot* BoxSlot = Column->AddChildToVerticalBox(LockInputBox))
		{
			BoxSlot->SetHorizontalAlignment(HAlign_Center);
			BoxSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		}

		UHorizontalBox* ButtonRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UVerticalBoxSlot* RowSlot = Column->AddChildToVerticalBox(ButtonRow))
		{
			RowSlot->SetHorizontalAlignment(HAlign_Center);
		}

		auto AddButton = [this, ButtonRow](const TCHAR* Caption, bool bConfirm) -> void
		{
			USizeBox* ButtonSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			ButtonSize->SetWidthOverride(130.0f);
			ButtonSize->SetHeightOverride(52.0f);
			if (UHorizontalBoxSlot* ButtonSlot = ButtonRow->AddChildToHorizontalBox(ButtonSize))
			{
				ButtonSlot->SetPadding(FMargin(6.0f));
			}

			UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
			ButtonSize->AddChild(Button);

			UMyBondageLifeWardrobeClickProxy* Proxy = NewObject<UMyBondageLifeWardrobeClickProxy>(this);
			Proxy->Owner = this;
			Proxy->bLockConfirm = bConfirm;
			Proxy->bLockCancel = !bConfirm;
			ClickProxies.Add(Proxy);
			Button->OnClicked.AddDynamic(Proxy, &UMyBondageLifeWardrobeClickProxy::HandleClicked);

			UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			Label->SetText(FText::FromString(Caption));
			Label->SetJustification(ETextJustify::Center);
			Label->SetColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f)));
			Button->AddChild(Label);
		};

		AddButton(TEXT("\u786E\u5B9A"), true);
		AddButton(TEXT("\u53D6\u6D88"), false);
	}

	const bool bUnlockPassword = (InLockType == 104);
	const bool bPassword = (InLockType == 4) || bUnlockPassword;

	LockInputTitle->SetText(bPassword
		? FText::FromString(TEXT("\u8F93\u5165\u5BC6\u7801"))
		: FText::FromString(bUnlockPassword ? TEXT("") : LockTitle(InLockType).ToString() + TEXT(" \u65F6\u957F")));
	LockInputHint->SetText(bPassword
		? FText::FromString(TEXT("4~8 \u4F4D\u7EAF\u6570\u5B57"))
		: FText::FromString(TEXT("\u683C\u5F0F \u65F6:\u5206:\u79D2\uFF0C\u4F8B\u5982 01:30:00")));
	LockInputBox->SetHintText(FText::FromString(bPassword ? TEXT("0000") : TEXT("HH:MM:SS")));
	LockInputBox->SetText(FText::GetEmpty());

	LockInputBackdrop->SetVisibility(ESlateVisibility::Visible);
}

void UMyBondageLifeWardrobeWidget::CloseLockInput()
{
	if (LockInputWidget)
	{
		LockInputWidget->CloseInput();
	}

	if (LockInputBackdrop)
	{
		LockInputBackdrop->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UMyBondageLifeWardrobeWidget::ConfirmLockInput()
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account || !LockInputBox)
	{
		return;
	}

	const FString Text = LockInputBox->GetText().ToString().TrimStartAndEnd();

	if (PendingLockType == 104)
	{
		const FMyBondageLifeRestraintLock Lock = GetLockForCurrentWardrobe(PickerSlot);
		if (Lock.LockType == 4 && CanUnlockFromWardrobe(Lock))
		{
			bClosePanelsOnNextChange = true;
			if (bFriendMode) { Account->UnlockRestraintFor(FriendAccount, PickerSlot, Text); }
			else { Account->UnlockRestraint(PickerSlot, Text); }
		}
	}
	else if (PendingLockType == 4)
	{
		bClosePanelsOnNextChange = true;
		PlayLockCue();
		if (bFriendMode) { Account->LockRestraintFor(FriendAccount, PickerSlot, 4, 0, Text); } else { Account->LockRestraint(PickerSlot, 4, 0, Text); }
	}
	else
	{
		bClosePanelsOnNextChange = true;
		PlayLockCue();
		if (bFriendMode) { Account->LockRestraintFor(FriendAccount, PickerSlot, PendingLockType, ParseDuration(Text), FString()); } else { Account->LockRestraint(PickerSlot, PendingLockType, ParseDuration(Text), FString()); }
	}

	CloseLockInput();
	CloseLockMenu();
}

void UMyBondageLifeWardrobeWidget::BuildLockWidgets()
{
	RefreshLockBadges();
}


bool UMyBondageLifeWardrobeWidget::IsLockTypeAllowed(int32 LockType) const
{
	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return false;
	}

	// Today only the local wardrobe is editable, so the actor is always the owner.
	// Keep the per-type rules here so opening a friend's wardrobe later needs no rewrite.
	const bool bSelf = true;

	if (bFriendMode)
	{
		// Someone else's wardrobe: 1/2 need a master contract, 3/4/5 the hierarchy rule.
		const int32 ActorClass = Account->GetCharacterClass();
		const int32 OwnerClass = Account->GetFriendClass(FriendAccount);

		if (LockType == 1 || LockType == 2)
		{
			return Account->GetContractRoleWith(FriendAccount) == EMyBondageLifeContractRole::Master;
		}

		if (LockType == 6)
		{
			// 恋人锁：只有与该账号存在恋人关系（lover / married）时才能用。
			for (const FMyBondageLifeRomanceEntry& Romance : Account->GetOwnRomances())
			{
				if (Romance.Account.Equals(FriendAccount, ESearchCase::IgnoreCase))
				{
					return true;
				}
			}
		return false;
		}

		return (ActorClass == 1 && OwnerClass >= 2) || (ActorClass == 2 && OwnerClass >= 2);
	}

	if (bSelf)
	{
		// 1/2 need a master, 3/4 must be applied by someone else, 5 allows self locking.
		return LockType == 5;
	}

	switch (LockType)
	{
	case 1:
	case 2:
		return Account->GetContractRoleWith(Account->GetAccountName()) == EMyBondageLifeContractRole::Master;
	case 3:
	case 4:
	case 5:
		return true;
	default:
		return false;
	}
}
void UMyBondageLifeWardrobeWidget::HandleRestraintsChanged()
{
	// Only a write closes the popups; a plain refresh (e.g. re-reading the viewed
	// wardrobe) must leave whatever the player has open alone.
	if (bClosePanelsOnNextChange)
	{
		bClosePanelsOnNextChange = false;
		CloseLockInput();
		CloseLockMenu();
		CloseRestraintPicker();
	}

	RefreshRestraintSlots();
	RefreshLockBadges();
	RefreshLockActionButton();
	RefreshAutoCancelAllOutfitButton();
	RefreshHandItemSlot();
	if (IsLocalHandsRestrained() && HandItemPicker)
	{
		HandItemPicker->ClosePicker();
	}
	UpdateLockUnlock();

	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (PendingViewedSlot != INDEX_NONE && Account && Account->HasViewedRestraintsFor(FriendAccount))
	{
		const int32 SlotIndex = PendingViewedSlot;
		PendingViewedSlot = INDEX_NONE;
		OpenRestraintPicker(SlotIndex);
	}
}
void UMyBondageLifeWardrobeWidget::EnterFriendMode(const FString& InAccount)
{
	CloseLockUnlock();
	CloseLockInput();
	CloseLockMenu();
	CloseRestraintPicker();
	PendingViewedSlot = INDEX_NONE;
	if (OutfitPicker) { OutfitPicker->ClosePicker(); }
	if (HandItemPicker) { HandItemPicker->ClosePicker(); }
	FriendAccount = InAccount;
	bFriendMode = !InAccount.IsEmpty();
	if (bFriendMode && BodyPresetMenu)
	{
		BodyPresetMenu->Close();
	}
	bPendingFriendOpen = bFriendMode;

	if (bFriendMode && BodyTabLabel)
	{
		// No body tab for somebody else's wardrobe.
		BodyTabLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.72f, 0.72f, 0.72f)));
	}

	SelectTab(bFriendMode ? 2 : 0);

	if (UWorld* SyncWorld = GetWorld())
	{
		SyncWorld->GetTimerManager().ClearTimer(ViewedSyncTimer);
		if (bFriendMode)
		{
			SyncWorld->GetTimerManager().SetTimer(ViewedSyncTimer, this,
				&UMyBondageLifeWardrobeWidget::SyncViewedAccount, 2.0f, true);
		}
	}

	RefreshRestraintSlots();
	RefreshLockBadges();
	RefreshLockActionButton();

	if (OutfitSlots)
	{
		OutfitSlots->SetViewAccount(bFriendMode ? FriendAccount : FString());
	}

	// 切换模式（含退出好友衣柜）后都要用对应数据重刷一次
	RefreshOutfitSlots();

	if (bFriendMode && !FriendAccount.IsEmpty())
	{
		if (UMyBondageLifeAccountSubsystem* OutfitAccount = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
		{
			OutfitAccount->RefreshOutfitsForAccount(FriendAccount);
		}
	}
	CharacterPreviewOrbitYaw = 8.0f;
	RefreshCharacterPreviewTarget();
}
void UMyBondageLifeWardrobeWidget::SyncViewedAccount()
{
	if (!bFriendMode || FriendAccount.IsEmpty())
	{
		return;
	}

	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr)
	{
		// The owner is not the one being pushed events, so poll their wardrobe while
		// it is on screen.
		Account->RefreshRestraintsFor(FriendAccount);
	}
}

namespace
{
	/** Designer assets use the W_ prefix; the old names still work as a fallback. */
	template <typename TWidget>
	TWidget* FindEither(UWidgetTree* Tree, const TCHAR* Preferred, const TCHAR* Legacy)
	{
		if (!Tree)
		{
			return nullptr;
		}

		if (TWidget* Found = Cast<TWidget>(Tree->FindWidget(Preferred)))
		{
			return Found;
		}

		return Cast<TWidget>(Tree->FindWidget(Legacy));
	}
}

	/** Finds the first UButton inside a widget subtree (the asset may wrap it). */
	UButton* FindButtonIn(UWidget* Root)
	{
		if (!Root)
		{
			return nullptr;
		}

		if (UButton* AsButton = Cast<UButton>(Root))
		{
			return AsButton;
		}

		if (UWidgetTree* Tree = Root->GetTypedOuter<UWidgetTree>())
		{
		}

		if (UPanelWidget* Panel = Cast<UPanelWidget>(Root))
		{
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
			{
				if (UButton* Found = FindButtonIn(Panel->GetChildAt(Index)))
				{
					return Found;
				}
			}
		}

		return nullptr;
	}

	UButton* FindNamedButton(UWidgetTree* Tree, const TCHAR* Preferred, const TCHAR* Legacy)
	{
		return FindButtonIn(FindEither<UWidget>(Tree, Preferred, Legacy));
	}
bool UMyBondageLifeWardrobeWidget::TryAdoptBlueprintLayout()
{
	if (!WidgetTree)
	{
		return false;
	}

	// The designer asset must provide the panel; everything else is optional.
	UBorder* ExistingPanel = FindEither<UBorder>(WidgetTree, TEXT("W_Panel"), TEXT("WardrobePanel"));
	if (!ExistingPanel)
	{
		return false;
	}

	PanelBorder = ExistingPanel;
	ShowCanvas = FindEither<UCanvasPanel>(WidgetTree, TEXT("W_Show"), TEXT("WardrobeShow"));
	ShowBorder = FindEither<UBorder>(WidgetTree, TEXT("W_Show_Border"), TEXT("WardrobeShowBorder"));

	BodyPage = FindEither<UCanvasPanel>(WidgetTree, TEXT("W_Page_Body"), TEXT("WardrobeBodyPage"));
	AppearancePage = FindEither<UCanvasPanel>(WidgetTree, TEXT("W_Page_Appearance"), TEXT("WardrobeAppearancePage"));
	RestraintPage = FindEither<UCanvasPanel>(WidgetTree, TEXT("W_Page_Restraint"), TEXT("WardrobeRestraintPage"));

	BodyTabLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Tab_Body_Label"), TEXT("BodyTabLabel"));
	AppearanceTabLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Tab_Appearance_Label"), TEXT("AppearanceTabLabel"));
	RestraintTabLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Tab_Restraint_Label"), TEXT("RestraintTabLabel"));

	HeightValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Height_Value"), TEXT("HeightValueLabel"));
	HeightDownButton = FindNamedButton(WidgetTree, TEXT("W_Height_Down"), TEXT("HeightDownButton"));
	HeightUpButton = FindNamedButton(WidgetTree, TEXT("W_Height_Up"), TEXT("HeightUpButton"));
	HeightDownLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Height_Down_Label"), TEXT("HeightDownLabel"));
	HeightUpLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Height_Up_Label"), TEXT("HeightUpLabel"));

	HairValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Hair_Value"), TEXT("HairValueLabel"));
	HairDownButton = FindNamedButton(WidgetTree, TEXT("W_Hair_Down"), TEXT("HairDownButton"));
	HairUpButton = FindNamedButton(WidgetTree, TEXT("W_Hair_Up"), TEXT("HairUpButton"));

	SkinValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Skin_Value"), TEXT("SkinValueLabel"));
	SkinDownButton = FindNamedButton(WidgetTree, TEXT("W_Skin_Down"), TEXT("SkinDownButton"));
	SkinUpButton = FindNamedButton(WidgetTree, TEXT("W_Skin_Up"), TEXT("SkinUpButton"));

	MakeupValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Makeup_Value"), TEXT("MakeupValueLabel"));
	MakeupDownButton = FindNamedButton(WidgetTree, TEXT("W_Makeup_Down"), TEXT("MakeupDownButton"));
	MakeupUpButton = FindNamedButton(WidgetTree, TEXT("W_Makeup_Up"), TEXT("MakeupUpButton"));

	EyeValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Eye_Value"), TEXT("EyeValueLabel"));
	EyeDownButton = FindNamedButton(WidgetTree, TEXT("W_Eye_Down"), TEXT("EyeDownButton"));
	EyeUpButton = FindNamedButton(WidgetTree, TEXT("W_Eye_Up"), TEXT("EyeUpButton"));

	BreastValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Breast_Value"), TEXT("BreastValueLabel"));
	BreastDownButton = FindNamedButton(WidgetTree, TEXT("W_Breast_Down"), TEXT("BreastDownButton"));
	BreastUpButton = FindNamedButton(WidgetTree, TEXT("W_Breast_Up"), TEXT("BreastUpButton"));
	WaistValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Waist_Value"), TEXT("WaistValueLabel"));
	WaistDownButton = FindNamedButton(WidgetTree, TEXT("W_Waist_Down"), TEXT("WaistDownButton"));
	WaistUpButton = FindNamedButton(WidgetTree, TEXT("W_Waist_Up"), TEXT("WaistUpButton"));
	ThighValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Thigh_Value"), TEXT("ThighValueLabel"));
	ThighDownButton = FindNamedButton(WidgetTree, TEXT("W_Thigh_Down"), TEXT("ThighDownButton"));
	ThighUpButton = FindNamedButton(WidgetTree, TEXT("W_Thigh_Up"), TEXT("ThighUpButton"));
	ButtValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Butt_Value"), TEXT("ButtValueLabel"));
	ButtDownButton = FindNamedButton(WidgetTree, TEXT("W_Butt_Down"), TEXT("ButtDownButton"));
	ButtUpButton = FindNamedButton(WidgetTree, TEXT("W_Butt_Up"), TEXT("ButtUpButton"));
	ShoulderValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Shoulder_Value"), TEXT("ShoulderValueLabel"));
	IdlePoseValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_IdlePose_Value"), TEXT("IdlePoseValueLabel"));
	IdlePoseDownButton = FindNamedButton(WidgetTree, TEXT("W_IdlePose_Down"), TEXT("IdlePoseDownButton"));
	IdlePoseUpButton = FindNamedButton(WidgetTree, TEXT("W_IdlePose_Up"), TEXT("IdlePoseUpButton"));
	WalkPoseValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_WalkPose_Value"), TEXT("WalkPoseValueLabel"));
	WalkPoseDownButton = FindNamedButton(WidgetTree, TEXT("W_WalkPose_Down"), TEXT("WalkPoseDownButton"));
	WalkPoseUpButton = FindNamedButton(WidgetTree, TEXT("W_WalkPose_Up"), TEXT("WalkPoseUpButton"));
	ShoulderDownButton = FindNamedButton(WidgetTree, TEXT("W_Shoulder_Down"), TEXT("ShoulderDownButton"));
	ShoulderUpButton = FindNamedButton(WidgetTree, TEXT("W_Shoulder_Up"), TEXT("ShoulderUpButton"));

	SkinColorValueLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_SkinColor_Value"), TEXT("SkinColorValueLabel"));
	SkinColorDownButton = FindNamedButton(WidgetTree, TEXT("W_SkinColor_Down"), TEXT("SkinColorDownButton"));
	SkinColorUpButton = FindNamedButton(WidgetTree, TEXT("W_SkinColor_Up"), TEXT("SkinColorUpButton"));

	if (!MakeupValueLabel && BodyPage)
	{
		UButton* Down = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		UTextBlock* DownText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		DownText->SetText(FText::FromString(TEXT("<")));
		Down->AddChild(DownText);
		if (UCanvasPanelSlot* S = BodyPage->AddChildToCanvas(Down)) { S->SetAnchors(FAnchors(0.0f,0.0f,0.0f,0.0f)); S->SetPosition(FVector2D(180.0f, 530.0f)); S->SetSize(FVector2D(64.0f,44.0f)); }
		Down->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleMakeupDownClicked);
		MakeupDownButton = Down;

		UButton* Up = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		UTextBlock* UpText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		UpText->SetText(FText::FromString(TEXT(">")));
		Up->AddChild(UpText);
		if (UCanvasPanelSlot* S = BodyPage->AddChildToCanvas(Up)) { S->SetAnchors(FAnchors(0.0f,0.0f,0.0f,0.0f)); S->SetPosition(FVector2D(470.0f, 530.0f)); S->SetSize(FVector2D(64.0f,44.0f)); }
		Up->OnClicked.AddDynamic(this, &UMyBondageLifeWardrobeWidget::HandleMakeupUpClicked);
		MakeupUpButton = Up;

		UTextBlock* Value = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Value->SetJustification(ETextJustify::Center);
		if (UCanvasPanelSlot* S = BodyPage->AddChildToCanvas(Value)) { S->SetAnchors(FAnchors(0.0f,0.0f,0.0f,0.0f)); S->SetPosition(FVector2D(276.0f, 542.0f)); S->SetSize(FVector2D(170.0f,44.0f)); }
		MakeupValueLabel = Value;
		RefreshMakeupLabel();
	}
	if (SkinDownButton)
	{
		SkinDownButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleSkinDownClicked);
	}
	if (SkinUpButton)
	{
		SkinUpButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleSkinUpClicked);
	}
	HairDownLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Hair_Down_Label"), TEXT("HairDownLabel"));
	HairUpLabel = FindEither<UTextBlock>(WidgetTree, TEXT("W_Hair_Up_Label"), TEXT("HairUpLabel"));

	bBlueprintLayout = true;
	UE_LOG(LogMyBondageLife, Log, TEXT("Wardrobe: using the designed widget layout."));
	return true;
}

void UMyBondageLifeWardrobeWidget::WireAdoptedLayout()
{
	if (UButton* SaveOutfitButton = FindNamedButton(WidgetTree, TEXT("W_SaveOutfitConfig"), TEXT("W_SaveOutfitConfig")))
	{
		SaveOutfitButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::OpenOutfitPresets);
	}
	if (UButton* AutoCancelButton = FindNamedButton(WidgetTree, TEXT("W_AutoCancelAllOutfit"), TEXT("W_AutoCancelAllOutfit")))
	{
		AutoCancelAllOutfitButton = AutoCancelButton;
		AutoCancelButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleAutoCancelAllOutfit);
	}
	if (UButton* SaveConfigButton = FindNamedButton(WidgetTree, TEXT("W_SaveConfig"), TEXT("W_SaveConfig")))
	{
		SaveConfigButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::OpenBodyPresets);
	}
	if (!WidgetTree)
	{
		return;
	}

	if (UButton* Button = FindNamedButton(WidgetTree, TEXT("W_Close"), TEXT("CloseButton")))
	{
		Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleCloseButtonClicked);
	}
	if (UButton* Button = FindNamedButton(WidgetTree, TEXT("W_Tab_Body"), TEXT("BodyTabButton")))
	{
		Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleBodyTabClicked);
	}
	if (UButton* Button = FindNamedButton(WidgetTree, TEXT("W_Tab_Appearance"), TEXT("AppearanceTabButton")))
	{
		Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleAppearanceTabClicked);
	}
	if (UButton* Button = FindNamedButton(WidgetTree, TEXT("W_Tab_Restraint"), TEXT("RestraintTabButton")))
	{
		Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleRestraintTabClicked);
	}
	if (UButton* Button = FindNamedButton(WidgetTree, TEXT("W_Height_Down"), TEXT("HeightDownButton")))
	{
		Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHeightDownClicked);
	}
	if (UButton* Button = FindNamedButton(WidgetTree, TEXT("W_Height_Up"), TEXT("HeightUpButton")))
	{
		Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHeightUpClicked);
	}
	if (UButton* Button = FindNamedButton(WidgetTree, TEXT("W_Hair_Down"), TEXT("HairDownButton")))
	{
		Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHairDownClicked);
	}
	if (UButton* Button = FindNamedButton(WidgetTree, TEXT("W_Hair_Up"), TEXT("HairUpButton")))
	{
		Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHairUpClicked);
	if (MakeupDownButton) { MakeupDownButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleMakeupDownClicked); }
	if (MakeupUpButton) { MakeupUpButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleMakeupUpClicked); }
	if (EyeDownButton) { EyeDownButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleEyeDownClicked); }
	if (EyeUpButton) { EyeUpButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleEyeUpClicked); }
	if (BreastDownButton) { BreastDownButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleBreastDownClicked); }
	if (BreastUpButton) { BreastUpButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleBreastUpClicked); }
	if (ShoulderDownButton) { ShoulderDownButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleShoulderDownClicked); }
	if (ShoulderUpButton) { ShoulderUpButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleShoulderUpClicked); }
	if (IdlePoseDownButton) { IdlePoseDownButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleIdlePoseDownClicked); }
	if (IdlePoseUpButton) { IdlePoseUpButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleIdlePoseUpClicked); }
	if (WalkPoseDownButton) { WalkPoseDownButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleWalkPoseDownClicked); }
	if (WalkPoseUpButton) { WalkPoseUpButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleWalkPoseUpClicked); }
	if (WaistDownButton) { WaistDownButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleWaistDownClicked); }
	if (WaistUpButton) { WaistUpButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleWaistUpClicked); }
	if (ThighDownButton) { ThighDownButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleThighDownClicked); }
	if (ThighUpButton) { ThighUpButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleThighUpClicked); }
	if (ButtDownButton) { ButtDownButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleButtDownClicked); }
	if (ButtUpButton) { ButtUpButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleButtUpClicked); }
	if (SkinColorDownButton) { SkinColorDownButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleSkinColorDownClicked); }
	if (SkinColorUpButton) { SkinColorUpButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleSkinColorUpClicked); }
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Wardrobe: adopted layout wired."));
}
bool UMyBondageLifeWardrobeWidget::TryAdoptPicker()
{
	if (!WidgetTree)
	{
		return false;
	}

	UBorder* AdoptedBackdrop = Cast<UBorder>(WidgetTree->FindWidget(TEXT("W_Picker")));
	if (!AdoptedBackdrop)
	{
		return false;
	}

	PickerBackdrop = AdoptedBackdrop;
	PickerTitle = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Picker_Title")));
	PickerGrid = Cast<UCanvasPanel>(WidgetTree->FindWidget(TEXT("W_Picker_Grid")));

	LockActionButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Picker_LockAction")));
	LockActionLabel = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Picker_LockAction_Label")));

	if (UButton* CancelButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Picker_Cancel"))))
	{
		UMyBondageLifeWardrobeClickProxy* Proxy = NewObject<UMyBondageLifeWardrobeClickProxy>(this);
		Proxy->Owner = this;
		Proxy->bClosePicker = true;
		ClickProxies.Add(Proxy);
		CancelButton->OnClicked.AddUniqueDynamic(Proxy, &UMyBondageLifeWardrobeClickProxy::HandleClicked);
	}

	if (LockActionButton)
	{
		UMyBondageLifeWardrobeClickProxy* Proxy = NewObject<UMyBondageLifeWardrobeClickProxy>(this);
		Proxy->Owner = this;
		Proxy->bLockAction = true;
		ClickProxies.Add(Proxy);
		LockActionButton->OnClicked.AddUniqueDynamic(Proxy, &UMyBondageLifeWardrobeClickProxy::HandleClicked);
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Wardrobe: using the designed slot picker."));
	return true;
}

void UMyBondageLifeWardrobeWidget::HandleGridSlotClicked(int32 SlotIndex)
{
	OpenRestraintPicker(SlotIndex);
}

void UMyBondageLifeWardrobeWidget::BP_ClosePanel()
{
	SetPanelOpen(false);
}

void UMyBondageLifeWardrobeWidget::BP_SelectTab(int32 TabIndex)
{
	SelectTab(TabIndex);
}

void UMyBondageLifeWardrobeWidget::BP_StepHeight(int32 Delta)
{
	if (Delta < 0)
	{
		HandleHeightDownClicked();
	}
	else if (Delta > 0)
	{
		HandleHeightUpClicked();
	}
}

void UMyBondageLifeWardrobeWidget::BP_StepHair(int32 Delta)
{
	if (Delta < 0)
	{
		HandleHairDownClicked();
	}
	else if (Delta > 0)
	{
		HandleHairUpClicked();
	}
}

void UMyBondageLifeWardrobeWidget::HandlePickerLockRequested(int32 SlotIndex)
{
	// The wardrobe still owns the lock menus.
	PickerSlot = SlotIndex;

	if (bFriendMode)
	{
		const UMyBondageLifeAccountSubsystem* Guard = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
		const AMyBondageLifeCharacter* OwnPawn = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn());
		if (!Guard || !Guard->CanEditRestraintsOf(FriendAccount) || (OwnPawn && OwnPawn->IsArmsRestrained()))
		{
			return;
		}
	}

	// Clicking 上锁 leaves the slot popup: only the lock menu should be on screen.
	if (RestraintPicker)
	{
		RestraintPicker->SetVisibility(ESlateVisibility::Collapsed);
	}

	HandleLockAction();
}
void UMyBondageLifeWardrobeWidget::HandleDesignedLockChosen(int32 LockType)
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	if (LockMenuWidget)
	{
		LockMenuWidget->CloseMenu();
	}

	// 2 / 4 / 5 need a duration or a password: reuse the existing popup.
	if (LockType == 2 || LockType == 4 || LockType == 5)
	{
		OpenLockInput(LockType);
		return;
	}

	bClosePanelsOnNextChange = true;
	PlayLockCue();

	if (bFriendMode)
	{
		Account->LockRestraintFor(FriendAccount, PickerSlot, LockType, 0, FString());
	}
	else
	{
		Account->LockRestraint(PickerSlot, LockType, 0, FString());
	}
}


void UMyBondageLifeWardrobeWidget::HandleDesignedLockConfirmed(int32 LockType, const FString& Text)
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	if (LockInputWidget)
	{
		LockInputWidget->CloseInput();
	}
	if (LockMenuWidget)
	{
		LockMenuWidget->CloseMenu();
	}

	if (LockType == 104)
	{
		const FMyBondageLifeRestraintLock Lock = GetLockForCurrentWardrobe(PickerSlot);
		if (Lock.LockType == 4 && CanUnlockFromWardrobe(Lock))
		{
			bClosePanelsOnNextChange = true;
			if (bFriendMode) { Account->UnlockRestraintFor(FriendAccount, PickerSlot, Text); }
			else { Account->UnlockRestraint(PickerSlot, Text); }
		}
		return;
	}

	bClosePanelsOnNextChange = true;
	PlayLockCue();

	if (LockType == 4)
	{
		if (bFriendMode) { Account->LockRestraintFor(FriendAccount, PickerSlot, 4, 0, Text); }
		else { Account->LockRestraint(PickerSlot, 4, 0, Text); }
		return;
	}

	const int32 Seconds = ParseDuration(Text);
	if (bFriendMode) { Account->LockRestraintFor(FriendAccount, PickerSlot, LockType, Seconds, FString()); }
	else { Account->LockRestraint(PickerSlot, LockType, Seconds, FString()); }
}
// ---------------------------------------------------------------------------
// Outfits (衣物页)
// ---------------------------------------------------------------------------

void UMyBondageLifeWardrobeWidget::BuildOutfitSlots()
{
	if (OutfitSlots || !WidgetTree)
	{
		return;
	}

	// Same contract as W_RestraintGrid: drop a WBP_OutfitSlots instance into the page,
	// name it W_OutfitSlots, done. No runtime creation, no forced size.
	OutfitSlots = Cast<UMyBondageLifeOutfitSlotsWidget>(WidgetTree->FindWidget(TEXT("W_OutfitSlots")));
	if (!OutfitSlots)
	{
		UE_LOG(LogMyBondageLife, Warning,
			TEXT("Wardrobe: no W_OutfitSlots widget found (add a WBP_OutfitSlots instance named W_OutfitSlots)."));
		return;
	}

	OutfitSlots->SetViewAccount(bFriendMode ? FriendAccount : FString());
	OutfitSlots->OnSlotClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleOutfitSlotClicked);
	OutfitSlots->OnColorRequested.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::OpenOutfitColorPicker);
	OutfitSlots->OnHandItemClicked.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHandItemClicked);

	if (UMyBondageLifeAccountSubsystem* OutfitAccount = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		OutfitAccount->OnOutfitsChanged.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleOutfitsChanged);
		OutfitAccount->OnAccountOutfitsChanged.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleAccountOutfitsChanged);
	}

	// Picker (shared for own / friend mode).
	UClass* PickerClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_OutfitPicker.WBP_OutfitPicker_C"));
	if (!PickerClass)
	{
		PickerClass = UMyBondageLifeOutfitPickerWidget::StaticClass();
	}

	OutfitPicker = CreateWidget<UMyBondageLifeOutfitPickerWidget>(this, PickerClass);
	if (OutfitPicker)
	{
		OutfitPicker->AddToViewport(70);
		OutfitPicker->OnItemChosen.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleOutfitItemChosen);
		OutfitPicker->OnRemoveChosen.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleOutfitRemoveChosen);
		OutfitPicker->ClosePicker();
	}

	UClass* HandPickerClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_HandItemPicker.WBP_HandItemPicker_C"));
	if (!HandPickerClass)
	{
		HandPickerClass = UMyBondageLifeHandItemPickerWidget::StaticClass();
	}

	HandItemPicker = CreateWidget<UMyBondageLifeHandItemPickerWidget>(this, HandPickerClass);
	if (HandItemPicker)
	{
		HandItemPicker->AddToViewport(71);
		HandItemPicker->OnItemChosen.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHandItemChosen);
		HandItemPicker->OnRemoveChosen.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHandItemRemoveChosen);
		HandItemPicker->ClosePicker();
	}

	if (UMyBondageLifeAccountSubsystem* HandAccount = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		HandAccount->OnHandItemChanged.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleHandItemChanged);
		HandAccount->OnAccountHandItemChanged.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleAccountHandItemChanged);
	}
}

void UMyBondageLifeWardrobeWidget::RefreshOwnOutfitPage()
{
	if (OutfitSlots)
	{
		OutfitSlots->SetViewAccount(FString());
	}
	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->RefreshOutfits(FString());
	}
}

void UMyBondageLifeWardrobeWidget::RefreshOutfitSlots()
{
	if (!OutfitSlots)
	{
		return;
	}

	if (const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr)
	{
		const TMap<int32, FString> Equipped = bFriendMode
			? Account->GetOutfitsForAccount(FriendAccount)
			: Account->GetEquippedOutfits();

		OutfitSlots->RefreshSlots(Equipped);
	}
	RefreshHandItemSlot();
}

void UMyBondageLifeWardrobeWidget::RefreshHandItemSlot()
{
	if (!OutfitSlots)
	{
		return;
	}

	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	const FString Target = bFriendMode ? FriendAccount : FString();
	OutfitSlots->RefreshHandItem(Account ? Account->GetHandItemForAccount(Target) : FString());
	OutfitSlots->SetHandItemButtonEnabled(!bFriendMode && !IsLocalHandsRestrained());
}

void UMyBondageLifeWardrobeWidget::OpenHandItemPicker()
{
	if (bFriendMode)
	{
		NotifyBlockedByRestraint(TEXT("\u53EA\u80FD\u4FEE\u6539\u81EA\u5DF1\u7684\u624B\u6301\u7269\u54C1\u3002"), true);
		return;
	}
	if (IsLocalHandsRestrained())
	{
		NotifyBlockedByRestraint(TEXT("\uFF08\u62D8\u675F\u72B6\u6001\u4E0B\u65E0\u6CD5\u66F4\u6539\u624B\u6301\u7269\u54C1\uFF09"), true);
		return;
	}
	if (!HandItemPicker)
	{
		return;
	}
	if (OutfitPicker)
	{
		OutfitPicker->ClosePicker();
	}

	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	HandItemPicker->OpenPicker(Account ? Account->GetHandItem() : FString());
}

void UMyBondageLifeWardrobeWidget::HandleHandItemClicked()
{
	OpenHandItemPicker();
}

void UMyBondageLifeWardrobeWidget::HandleHandItemChosen(FName ItemId)
{
	if (bFriendMode || IsLocalHandsRestrained())
	{
		return;
	}
	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->EquipHandItem(ItemId.ToString());
	}
	RefreshHandItemSlot();
}

void UMyBondageLifeWardrobeWidget::HandleHandItemRemoveChosen()
{
	if (bFriendMode || IsLocalHandsRestrained())
	{
		return;
	}
	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->UnequipHandItem();
	}
	RefreshHandItemSlot();
}

void UMyBondageLifeWardrobeWidget::HandleHandItemChanged()
{
	RefreshHandItemSlot();
}

void UMyBondageLifeWardrobeWidget::HandleAccountHandItemChanged(const FString& AccountName)
{
	if (bFriendMode && FriendAccount.Equals(AccountName, ESearchCase::IgnoreCase))
	{
		RefreshHandItemSlot();
	}
}

void UMyBondageLifeWardrobeWidget::LogAllTexts()
{
	if (!WidgetTree)
	{
		return;
	}

	TArray<UWidget*> AllWidgets;
	WidgetTree->GetAllWidgets(AllWidgets);
	for (UWidget* Candidate : AllWidgets)
	{
		if (UTextBlock* Label = Cast<UTextBlock>(Candidate))
		{
			const FString Text = Label->GetText().ToString();
			if (!Text.IsEmpty())
			{
				UE_LOG(LogMyBondageLife, Log, TEXT("Wardrobe: text %s = %s"),
					*Label->GetName(), *Text.Left(60));
			}
		}
	}
}
void UMyBondageLifeWardrobeWidget::HandleOutfitSlotClicked(int32 SlotIndex)
{
	if (IsLocalHandsRestrained())
	{
		NotifyBlockedByRestraint(TEXT("\uFF08\u62D8\u675F\u72B6\u6001\u4E0B\u65E0\u6CD5\u66F4\u6539\u4EBA\u7269\u8863\u7269\uFF09"), true);
		return;
	}
	if (!CanEditOutfitsOfCurrentWardrobe())
	{
		NotifyBlockedByRestraint(TEXT("\u6CA1\u6709\u6743\u9650\u4FEE\u6539\u5BF9\u65B9\u7684\u8863\u7269\u3002"), true);
		return;
	}

	OpenOutfitPicker(SlotIndex);
}

void UMyBondageLifeWardrobeWidget::OpenOutfitPicker(int32 SlotIndex)
{
	if (IsLocalHandsRestrained() || !CanEditOutfitsOfCurrentWardrobe())
	{
		return;
	}
	if (!OutfitPicker)
	{
		return;
	}
	if (HandItemPicker)
	{
		HandItemPicker->ClosePicker();
	}

	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;

	TMap<int32, FString> Equipped;
	if (Account)
	{
		if (bFriendMode && !FriendAccount.IsEmpty())
		{
			Equipped = Account->GetOutfitsForAccount(FriendAccount);
		}
		else
		{
			Equipped = Account->GetEquippedOutfits();
		}
	}

	OutfitPicker->OpenForAccountSlot(SlotIndex, Equipped, bFriendMode ? FriendAccount : FString());
}

void UMyBondageLifeWardrobeWidget::HandleOutfitItemChosen(int32 SlotIndex)
{
	if (IsLocalHandsRestrained() || !CanEditOutfitsOfCurrentWardrobe())
	{
		return;
	}
	if (!OutfitPicker)
	{
		return;
	}

	const FString ItemId = OutfitPicker->GetChosenItemId();
	const FString Target = bFriendMode ? FriendAccount : FString();
	if (ItemId.IsEmpty() || !OutfitPicker->GetViewAccount().Equals(Target, ESearchCase::IgnoreCase))
	{
		return;
	}

	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr)
	{
		if (bFriendMode)
		{
			Account->EquipOutfitFor(FriendAccount, SlotIndex, ItemId);
		}
		else
		{
			Account->EquipOutfit(SlotIndex, ItemId);
		}
	}
}

void UMyBondageLifeWardrobeWidget::HandleOutfitRemoveChosen(int32 SlotIndex)
{
	if (IsLocalHandsRestrained() || !CanEditOutfitsOfCurrentWardrobe())
	{
		return;
	}
	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr)
	{
		if (bFriendMode)
		{
			Account->UnequipOutfitFor(FriendAccount, SlotIndex);
		}
		else
		{
			Account->UnequipOutfit(SlotIndex);
			Account->ClearOutfitColors(SlotIndex);
			if (AMyBondageLifeCharacter* Char = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn())) { Char->ClearOutfitColorsForUI(SlotIndex); }
		}
	}
}

void UMyBondageLifeWardrobeWidget::HandleOutfitsChanged()
{
	RefreshOutfitSlots();
	RefreshAutoCancelAllOutfitButton();
}
bool UMyBondageLifeWardrobeWidget::IsLocalHandsRestrained() const
{
	if (const APlayerController* PC = GetOwningPlayer())
	{
		if (const AMyBondageLifeCharacter* Character = Cast<AMyBondageLifeCharacter>(PC->GetPawn()))
		{
			return Character->GetArmActive();
		}
	}
	return false;
}

bool UMyBondageLifeWardrobeWidget::CanEditOutfitsOfCurrentWardrobe() const
{
	if (!bFriendMode)
	{
		return true;
	}
	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	return Account && !FriendAccount.IsEmpty() && Account->IsFriend(FriendAccount);
}

void UMyBondageLifeWardrobeWidget::RefreshAutoCancelAllOutfitButton()
{
	if (AutoCancelAllOutfitButton)
	{
		AutoCancelAllOutfitButton->SetIsEnabled(!IsLocalHandsRestrained() && CanEditOutfitsOfCurrentWardrobe());
	}
}

void UMyBondageLifeWardrobeWidget::HandleAutoCancelAllOutfit()
{
	if (IsLocalHandsRestrained())
	{
		NotifyBlockedByRestraint(TEXT("\uFF08\u62D8\u675F\u72B6\u6001\u4E0B\u65E0\u6CD5\u66F4\u6539\u4EBA\u7269\u8863\u7269\uFF09"), true);
		RefreshAutoCancelAllOutfitButton();
		return;
	}
	if (!CanEditOutfitsOfCurrentWardrobe())
	{
		NotifyBlockedByRestraint(TEXT("\u6CA1\u6709\u6743\u9650\u4FEE\u6539\u5BF9\u65B9\u7684\u8863\u7269\u3002"), true);
		RefreshAutoCancelAllOutfitButton();
		return;
	}

	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account)
	{
		return;
	}

	const TMap<int32, FString> Equipped = bFriendMode
		? Account->GetOutfitsForAccount(FriendAccount)
		: Account->GetEquippedOutfits();
	TArray<int32> Slots;
	for (const TPair<int32, FString>& Pair : Equipped)
	{
		if (!Pair.Value.IsEmpty())
		{
			Slots.Add(Pair.Key);
		}
	}
	Slots.Sort();
	for (const int32 OutfitSlot : Slots)
	{
		if (bFriendMode)
		{
			Account->UnequipOutfitFor(FriendAccount, OutfitSlot);
		}
		else
		{
			Account->UnequipOutfit(OutfitSlot);
			Account->ClearOutfitColors(OutfitSlot);
			if (AMyBondageLifeCharacter* Character = Cast<AMyBondageLifeCharacter>(GetOwningPlayer() ? GetOwningPlayer()->GetPawn() : nullptr))
			{
				Character->ClearOutfitColorsForUI(OutfitSlot);
			}
		}
	}
	RefreshOutfitSlots();
	RefreshAutoCancelAllOutfitButton();
}

void UMyBondageLifeWardrobeWidget::NotifyBlockedByRestraint(const FString& Message, bool bShowOnHud)
{
	if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
	{
		PC->ShowSystemChatMessage(Message);
		if (bShowOnHud) { PC->ShowBoardcastText(Message); }
	}
}

void UMyBondageLifeWardrobeWidget::HandleAccountOutfitsChanged(const FString& Account)
{
	if (bFriendMode && Account.Equals(FriendAccount, ESearchCase::IgnoreCase))
	{
		RefreshOutfitSlots();
	}
	else if (Account.Equals(FriendAccount, ESearchCase::IgnoreCase))
	{
		RefreshOutfitSlots();
	}
}

// ---------------------------------------------------------------------------
// Skin row (mirrors the hair row)
// ---------------------------------------------------------------------------

void UMyBondageLifeWardrobeWidget::RefreshSkinLabel()
{
	if (!SkinValueLabel)
	{
		return;
	}

	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	const int32 CurrentId = Account ? Account->GetSkinId() : 1;

	SkinValueLabel->SetText(FText::FromString(FMyBondageLifeSkinCatalog::GetSkinName(CurrentId)));
}

void UMyBondageLifeWardrobeWidget::HandleSkinDownClicked()
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	const int32 NextId = FMyBondageLifeSkinCatalog::GetNextSkinId(Account->GetSkinId(), -1);
	Account->RequestUpdateSkin(NextId);

	if (APlayerController* PC = GetOwningPlayer())
	{
		if (AMyBondageLifeCharacter* Character = Cast<AMyBondageLifeCharacter>(PC->GetPawn()))
		{
			Character->ServerSetSkin(NextId);
		}
	}

	RefreshSkinLabel();
}

void UMyBondageLifeWardrobeWidget::HandleSkinUpClicked()
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	const int32 NextId = FMyBondageLifeSkinCatalog::GetNextSkinId(Account->GetSkinId(), 1);
	Account->RequestUpdateSkin(NextId);

	if (APlayerController* PC = GetOwningPlayer())
	{
		if (AMyBondageLifeCharacter* Character = Cast<AMyBondageLifeCharacter>(PC->GetPawn()))
		{
			Character->ServerSetSkin(NextId);
		}
	}

	RefreshSkinLabel();
}
void UMyBondageLifeWardrobeWidget::HandleSkinChanged(int32 InSkinId)
{
	RefreshSkinLabel();
}
void UMyBondageLifeWardrobeWidget::OpenOutfitColorPicker(int32 SlotIndex, int32 Channel)
{
	if (IsLocalHandsRestrained() || !CanEditOutfitsOfCurrentWardrobe())
	{
		NotifyBlockedByRestraint(TEXT("\u6CA1\u6709\u6743\u9650\u4FEE\u6539\u5BF9\u65B9\u7684\u8863\u7269\u3002"), true);
		return;
	}
	if (!OutfitColorPicker)
	{
		UClass* PickerClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_ColorPicker.WBP_ColorPicker_C"));
		if (PickerClass)
		{
			OutfitColorPicker = CreateWidget<UMyBondageLifeColorPickerWidget>(this, PickerClass);
			UE_LOG(LogMyBondageLife, Log, TEXT("ColorPicker: created class %s from WBP_ColorPicker"), OutfitColorPicker ? *OutfitColorPicker->GetClass()->GetName() : TEXT("null"));
			if (OutfitColorPicker)
			{
				OutfitColorPicker->AddToViewport(310);
				OutfitColorPicker->OnColorCommitted.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleOutfitColorCommitted);
			}
		}
	}

	if (!OutfitColorPicker)
	{
		return;
	}

	// 衣物使用自己的回调（否则会沿用上一次的拘束回调）
	OutfitColorPicker->OnColorCommitted.Clear();
	OutfitColorPicker->OnColorCommitted.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleOutfitColorCommitted);

	FString CurrentHex;
	if (const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		// 好友衣柜读对方的颜色，自己的读本地缓存
		const TMap<int32, FString> Colors = (bFriendMode && !FriendAccount.IsEmpty())
			? Account->GetOutfitColorsForAccount(FriendAccount).FindRef(SlotIndex)
			: Account->GetOutfitColors(SlotIndex);
		if (const FString* Found = Colors.Find(Channel))
		{
			CurrentHex = *Found;
		}
	}

	if (CurrentHex.IsEmpty())
	{
		if (const AMyBondageLifeCharacter* Char = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn()))
		{
			CurrentHex = Char->GetAppliedRestraintColorHexForUI(SlotIndex, Channel);
			if (CurrentHex.IsEmpty()) { CurrentHex = Char->GetRestraintDefaultColorHexForUI(SlotIndex, Channel); }
		}
	}
	OutfitColorPicker->OpenForColor(SlotIndex, Channel, CurrentHex);
}

void UMyBondageLifeWardrobeWidget::HandleOutfitColorCommitted(int32 SlotIndex, int32 Channel, const FString& HexColor)
{
	if (IsLocalHandsRestrained() || !CanEditOutfitsOfCurrentWardrobe())
	{
		return;
	}
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	// 立即在本机生效，再写服务端（好友衣柜则写对方的存档）。
	if (!bFriendMode)
	{
		if (AMyBondageLifeCharacter* Character = Cast<AMyBondageLifeCharacter>(GetOwningPlayer() ? GetOwningPlayer()->GetPawn() : nullptr))
		{
			Character->SetOutfitColorChannel(SlotIndex, Channel, HexColor);
		}
	}

	Account->SetOutfitColor(SlotIndex, Channel, HexColor, bFriendMode ? FriendAccount : FString());
}
void UMyBondageLifeWardrobeWidget::OpenRestraintColorPicker(int32 SlotIndex, int32 Channel)
{
	if (bFriendMode)
	{
		const UMyBondageLifeAccountSubsystem* Guard = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
		if (!Guard || !Guard->CanEditRestraintsOf(FriendAccount) || IsLocalHandsRestrained())
		{
			NotifyBlockedByRestraint(TEXT("\u6CA1\u6709\u6743\u9650\u4FEE\u6539\u5BF9\u65B9\u7684\u62D8\u675F\u3002"), true);
			return;
		}
	}
	if (!OutfitColorPicker)
	{
		UClass* PickerClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_ColorPicker.WBP_ColorPicker_C"));
		if (PickerClass)
		{
			OutfitColorPicker = CreateWidget<UMyBondageLifeColorPickerWidget>(this, PickerClass);
			UE_LOG(LogMyBondageLife, Log, TEXT("ColorPicker: created class %s from WBP_ColorPicker"), OutfitColorPicker ? *OutfitColorPicker->GetClass()->GetName() : TEXT("null"));
			if (OutfitColorPicker)
			{
				OutfitColorPicker->AddToViewport(310);
			}
		}
	}

	if (!OutfitColorPicker)
	{
		return;
	}

	// 复用同一个取色器：先解绑衣物回调，改绑拘束回调
	OutfitColorPicker->OnColorCommitted.Clear();
	OutfitColorPicker->OnColorCommitted.AddUniqueDynamic(this, &UMyBondageLifeWardrobeWidget::HandleRestraintColorCommitted);

	FString CurrentHex;
	if (const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		const TMap<int32, FString> Colors = Account->GetRestraintColors(SlotIndex);
		if (const FString* Found = Colors.Find(Channel))
		{
			CurrentHex = *Found;
		}
	}

	if (CurrentHex.IsEmpty())
	{
		if (const AMyBondageLifeCharacter* Char = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn()))
		{
			CurrentHex = Char->GetAppliedRestraintColorHexForUI(SlotIndex, Channel);
			if (CurrentHex.IsEmpty()) { CurrentHex = Char->GetRestraintDefaultColorHexForUI(SlotIndex, Channel); }
		}
	}
	OutfitColorPicker->OpenForColor(SlotIndex, Channel, CurrentHex);
}

void UMyBondageLifeWardrobeWidget::HandleRestraintColorCommitted(int32 SlotIndex, int32 Channel, const FString& HexColor)
{
	if (bFriendMode)
	{
		const UMyBondageLifeAccountSubsystem* Guard = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
		if (!Guard || !Guard->CanEditRestraintsOf(FriendAccount) || IsLocalHandsRestrained())
		{
			return;
		}
	}
	if (AMyBondageLifeCharacter* Character = Cast<AMyBondageLifeCharacter>(GetOwningPlayer() ? GetOwningPlayer()->GetPawn() : nullptr))
	{
		if (!bFriendMode)
		{
			Character->SetRestraintColorChannel(SlotIndex, Channel, HexColor);
		}
	}

	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->SetRestraintColor(SlotIndex, Channel, HexColor, bFriendMode ? FriendAccount : FString());

		// 自己染色后重新下发，远端才能立刻看到新颜色
		if (!bFriendMode)
		{
			Account->OnRestraintsChanged.Broadcast();
		}
	}
}

bool UMyBondageLifeWardrobeWidget::CloseTopPopup()
{
	if (bHiddenForBondage)
	{
		return false;
	}

	if (BodyPresetMenu && BodyPresetMenu->CloseTopPopup())
	{
		return true;
	}

	auto IsShown = [](const UWidget* Widget)
	{
		return Widget && Widget->GetVisibility() != ESlateVisibility::Collapsed
			&& Widget->GetVisibility() != ESlateVisibility::Hidden;
	};

	if (LockUnlockWidget)
	{
		CloseLockUnlock();
		return true;
	}

	if (IsShown(LockInputWidget) || IsShown(LockInputBackdrop))
	{
		CloseLockInput();
		return true;
	}

	if (IsShown(LockMenuWidget))
	{
		LockMenuWidget->CloseMenu();
		return true;
	}

	if (IsShown(OutfitColorPicker))
	{
		OutfitColorPicker->ClosePicker();
		return true;
	}

	if (IsShown(OutfitPicker))
	{
		OutfitPicker->ClosePicker();
		return true;
	}

	if (IsShown(HandItemPicker))
	{
		HandItemPicker->ClosePicker();
		return true;
	}

	if (IsShown(RestraintPicker))
	{
		RestraintPicker->ClosePicker();
		return true;
	}

	return false;
}

void UMyBondageLifeWardrobeWidget::RefreshMakeupLabel()
{
	MakeupId = FMyBondageLifeMakeupCatalog::ClampId(MakeupId);
	if (MakeupValueLabel)
	{
		const FMyBondageLifeMakeupItem* Item = FMyBondageLifeMakeupCatalog::Find(MakeupId);
		const FString Text = (Item && !Item->Name.IsEmpty()) ? Item->Name : FString::Printf(TEXT("%d"), MakeupId);
		MakeupValueLabel->SetText(FText::FromString(Text));
	}

	const int32 Prev = FMyBondageLifeMakeupCatalog::StepId(MakeupId, -1);
	const int32 Next = FMyBondageLifeMakeupCatalog::StepId(MakeupId, 1);
	if (MakeupDownButton) { MakeupDownButton->SetIsEnabled(Prev != MakeupId); }
	if (MakeupUpButton) { MakeupUpButton->SetIsEnabled(Next != MakeupId); }
}

void UMyBondageLifeWardrobeWidget::StepMakeup(int32 Delta)
{
	const int32 NewId = FMyBondageLifeMakeupCatalog::StepId(MakeupId, Delta);
	if (NewId == MakeupId)
	{
		return;
	}

	MakeupId = NewId;
	RefreshMakeupLabel();

	if (AMyBondageLifeCharacter* Character = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn()))
	{
		Character->SetMakeupIndexPublic(NewId);
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->RequestUpdateMakeup(NewId);
		}
	}
}

void UMyBondageLifeWardrobeWidget::HandleMakeupDownClicked()
{
	StepMakeup(-1);
}

void UMyBondageLifeWardrobeWidget::HandleMakeupUpClicked()
{
	StepMakeup(1);
}

void UMyBondageLifeWardrobeWidget::RefreshEyeLabel()
{
	EyeId = FMyBondageLifeEyeCatalog::ClampId(EyeId);
	if (EyeValueLabel)
	{
		const FMyBondageLifeEyeItem* Item = FMyBondageLifeEyeCatalog::Find(EyeId);
		const FString Text = (Item && !Item->Name.IsEmpty()) ? Item->Name : FString::Printf(TEXT("%d"), EyeId);
		EyeValueLabel->SetText(FText::FromString(Text));
	}

	const int32 Prev = FMyBondageLifeEyeCatalog::StepId(EyeId, -1);
	const int32 Next = FMyBondageLifeEyeCatalog::StepId(EyeId, 1);
	if (EyeDownButton) { EyeDownButton->SetIsEnabled(Prev != EyeId); }
	if (EyeUpButton) { EyeUpButton->SetIsEnabled(Next != EyeId); }
}

void UMyBondageLifeWardrobeWidget::StepEye(int32 Delta)
{
	const int32 NewId = FMyBondageLifeEyeCatalog::StepId(EyeId, Delta);
	if (NewId == EyeId)
	{
		return;
	}

	EyeId = NewId;
	RefreshEyeLabel();

	if (AMyBondageLifeCharacter* Character = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn()))
	{
		Character->SetEyeIndexPublic(NewId);
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->RequestUpdateEye(NewId);
		}
	}
}

void UMyBondageLifeWardrobeWidget::HandleEyeDownClicked()
{
	StepEye(-1);
}

void UMyBondageLifeWardrobeWidget::HandleEyeUpClicked()
{
	StepEye(1);
}


void UMyBondageLifeWardrobeWidget::RefreshBodyProportionLabels()
{
	static const TCHAR* BreastNames[] = { TEXT("\u5C0F\u53F7"), TEXT("\u6B63\u5E38"), TEXT("\u5927\u53F7"), TEXT("\u8D85\u5927\u53F7") };
	static const TCHAR* SizeNames[] = { TEXT("\u5C0F\u53F7"), TEXT("\u6B63\u5E38"), TEXT("\u5927\u53F7") };

	BreastSizeIndex = FMath::Clamp(BreastSizeIndex, 0, 3);
	WaistSizeIndex = FMath::Clamp(WaistSizeIndex, 0, 2);
	ThighSizeIndex = FMath::Clamp(ThighSizeIndex, 0, 2);

	if (BreastValueLabel) { BreastValueLabel->SetText(FText::FromString(BreastNames[BreastSizeIndex])); }
	if (WaistValueLabel) { WaistValueLabel->SetText(FText::FromString(SizeNames[WaistSizeIndex])); }
	if (ThighValueLabel) { ThighValueLabel->SetText(FText::FromString(SizeNames[ThighSizeIndex])); }
	static const TCHAR* ShoulderNames[] = { TEXT("\u6B63\u5E38"), TEXT("\u5C0F\u53F7") };
	ShoulderSizeIndex = FMath::Clamp(ShoulderSizeIndex, 0, 1);
	if (ShoulderValueLabel) { ShoulderValueLabel->SetText(FText::FromString(ShoulderNames[ShoulderSizeIndex])); }
	if (ShoulderDownButton) { ShoulderDownButton->SetIsEnabled(ShoulderSizeIndex > 0); }
	if (ShoulderUpButton) { ShoulderUpButton->SetIsEnabled(ShoulderSizeIndex < 1); }

	if (BreastDownButton) { BreastDownButton->SetIsEnabled(BreastSizeIndex > 0); }
	if (BreastUpButton) { BreastUpButton->SetIsEnabled(BreastSizeIndex < 3); }
	if (WaistDownButton) { WaistDownButton->SetIsEnabled(WaistSizeIndex > 0); }
	if (WaistUpButton) { WaistUpButton->SetIsEnabled(WaistSizeIndex < 2); }
	if (ThighDownButton) { ThighDownButton->SetIsEnabled(ThighSizeIndex > 0); }
	if (ThighUpButton) { ThighUpButton->SetIsEnabled(ThighSizeIndex < 2); }
	static const TCHAR* ButtNames[] = { TEXT("较小"), TEXT("正常"), TEXT("丰满") };
	if (ButtValueLabel) { ButtValueLabel->SetText(FText::FromString(ButtNames[ButtSizeIndex])); }
	if (ButtDownButton) { ButtDownButton->SetIsEnabled(ButtSizeIndex > 0); }
	if (ButtUpButton) { ButtUpButton->SetIsEnabled(ButtSizeIndex < 2); }
}

void UMyBondageLifeWardrobeWidget::StepBodyProportion(int32 Kind, int32 Delta)
{
	if (Kind == 0) { BreastSizeIndex = FMath::Clamp(BreastSizeIndex + Delta, 0, 3); }
	else if (Kind == 1) { WaistSizeIndex = FMath::Clamp(WaistSizeIndex + Delta, 0, 2); }
	else if (Kind == 2) { ThighSizeIndex = FMath::Clamp(ThighSizeIndex + Delta, 0, 2); }
	else { ShoulderSizeIndex = FMath::Clamp(ShoulderSizeIndex + Delta, 0, 1); }

	RefreshBodyProportionLabels();

	if (AMyBondageLifeCharacter* Character = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn()))
	{
		Character->SetBodyProportionsPublic(BreastSizeIndex, WaistSizeIndex, ThighSizeIndex, ShoulderSizeIndex);
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->RequestUpdateBodyProportions(BreastSizeIndex, WaistSizeIndex, ThighSizeIndex, ShoulderSizeIndex);
		}
	}
}

void UMyBondageLifeWardrobeWidget::HandleBreastDownClicked() { StepBodyProportion(0, -1); }
void UMyBondageLifeWardrobeWidget::HandleBreastUpClicked() { StepBodyProportion(0, 1); }
void UMyBondageLifeWardrobeWidget::HandleWaistDownClicked() { StepBodyProportion(1, -1); }
void UMyBondageLifeWardrobeWidget::HandleWaistUpClicked() { StepBodyProportion(1, 1); }
void UMyBondageLifeWardrobeWidget::HandleThighDownClicked() { StepBodyProportion(2, -1); }
void UMyBondageLifeWardrobeWidget::HandleThighUpClicked() { StepBodyProportion(2, 1); }
void UMyBondageLifeWardrobeWidget::HandleButtDownClicked() { StepButtSize(-1); }
void UMyBondageLifeWardrobeWidget::HandleButtUpClicked() { StepButtSize(1); }

void UMyBondageLifeWardrobeWidget::StepButtSize(int32 Delta)
{
	const int32 NewIndex = FMath::Clamp(ButtSizeIndex + Delta, 0, 2);
	if (NewIndex == ButtSizeIndex)
	{
		return;
	}
	ButtSizeIndex = NewIndex;
	RefreshBodyProportionLabels();

	if (auto* Character = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn()))
	{
		Character->SetButtIndex(NewIndex);
		if (!Character->HasAuthority())
		{
			Character->ServerSetButtIndex(NewIndex);
		}
	}
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (auto* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->RequestUpdateButtIndex(NewIndex);
		}
	}
}

void UMyBondageLifeWardrobeWidget::HandleShoulderDownClicked() { StepBodyProportion(3, -1); }
void UMyBondageLifeWardrobeWidget::HandleShoulderUpClicked() { StepBodyProportion(3, 1); }


void UMyBondageLifeWardrobeWidget::RefreshPoseLabels()
{
	IdlePoseIndex = FMath::Clamp(IdlePoseIndex, 0, 2);
	WalkPoseIndex = FMath::Clamp(WalkPoseIndex, 0, 1);
	if (IdlePoseValueLabel)
	{
		IdlePoseValueLabel->SetText(FText::FromString(FString::Printf(TEXT("姿势%d"), IdlePoseIndex)));
	}
	if (WalkPoseValueLabel)
	{
		WalkPoseValueLabel->SetText(FText::FromString(FString::Printf(TEXT("动画%d"), WalkPoseIndex)));
	}
	if (IdlePoseDownButton) { IdlePoseDownButton->SetIsEnabled(IdlePoseIndex > 0); }
	if (IdlePoseUpButton) { IdlePoseUpButton->SetIsEnabled(IdlePoseIndex < 2); }
	if (WalkPoseDownButton) { WalkPoseDownButton->SetIsEnabled(WalkPoseIndex > 0); }
	if (WalkPoseUpButton) { WalkPoseUpButton->SetIsEnabled(WalkPoseIndex < 1); }
}

void UMyBondageLifeWardrobeWidget::HandleIdlePoseDownClicked() { IdlePoseIndex = FMath::Clamp(IdlePoseIndex - 1, 0, 2); RefreshPoseLabels(); if (UMyBondageLifeAccountSubsystem* A = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr) { A->RequestUpdatePoses(IdlePoseIndex, WalkPoseIndex); } if (AMyBondageLifeCharacter* C = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn())) { C->SetPoseTypes(IdlePoseIndex, WalkPoseIndex); } }
void UMyBondageLifeWardrobeWidget::HandleIdlePoseUpClicked() { IdlePoseIndex = FMath::Clamp(IdlePoseIndex + 1, 0, 2); RefreshPoseLabels(); if (UMyBondageLifeAccountSubsystem* A = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr) { A->RequestUpdatePoses(IdlePoseIndex, WalkPoseIndex); } if (AMyBondageLifeCharacter* C = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn())) { C->SetPoseTypes(IdlePoseIndex, WalkPoseIndex); } }
void UMyBondageLifeWardrobeWidget::HandleWalkPoseDownClicked() { WalkPoseIndex = FMath::Clamp(WalkPoseIndex - 1, 0, 1); RefreshPoseLabels(); if (UMyBondageLifeAccountSubsystem* A = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr) { A->RequestUpdatePoses(IdlePoseIndex, WalkPoseIndex); } if (AMyBondageLifeCharacter* C = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn())) { C->SetPoseTypes(IdlePoseIndex, WalkPoseIndex); } }
void UMyBondageLifeWardrobeWidget::HandleWalkPoseUpClicked() { WalkPoseIndex = FMath::Clamp(WalkPoseIndex + 1, 0, 1); RefreshPoseLabels(); if (UMyBondageLifeAccountSubsystem* A = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr) { A->RequestUpdatePoses(IdlePoseIndex, WalkPoseIndex); } if (AMyBondageLifeCharacter* C = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn())) { C->SetPoseTypes(IdlePoseIndex, WalkPoseIndex); } }
void UMyBondageLifeWardrobeWidget::RefreshSkinColorLabel()
{
	SkinColorId = FMyBondageLifeSkinColorCatalog::ClampId(SkinColorId);
	if (SkinColorValueLabel)
	{
		const FMyBondageLifeSkinColorItem* Item = FMyBondageLifeSkinColorCatalog::Find(SkinColorId);
		const FString Text = (Item && !Item->Name.IsEmpty()) ? Item->Name : FString::Printf(TEXT("%d"), SkinColorId);
		SkinColorValueLabel->SetText(FText::FromString(Text));
	}
	if (SkinColorDownButton) { SkinColorDownButton->SetIsEnabled(FMyBondageLifeSkinColorCatalog::StepId(SkinColorId, -1) != SkinColorId); }
	if (SkinColorUpButton) { SkinColorUpButton->SetIsEnabled(FMyBondageLifeSkinColorCatalog::StepId(SkinColorId, 1) != SkinColorId); }
}

void UMyBondageLifeWardrobeWidget::StepSkinColor(int32 Delta)
{
	const int32 NewId = FMyBondageLifeSkinColorCatalog::StepId(SkinColorId, Delta);
	if (NewId == SkinColorId) { return; }
	SkinColorId = NewId;
	RefreshSkinColorLabel();

	if (AMyBondageLifeCharacter* Character = Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn()))
	{
		Character->SetSkinColorIndexPublic(SkinColorId);
	}
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->RequestUpdateSkinColor(SkinColorId);
		}
	}
}

void UMyBondageLifeWardrobeWidget::HandleSkinColorDownClicked() { StepSkinColor(-1); }
void UMyBondageLifeWardrobeWidget::HandleSkinColorUpClicked() { StepSkinColor(1); }
