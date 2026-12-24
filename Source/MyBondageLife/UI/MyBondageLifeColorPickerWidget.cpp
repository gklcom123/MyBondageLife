// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeColorPickerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Engine/Texture2D.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "MyBondageLife.h"

namespace
{
	bool ParseHexColor(const FString& Input, FLinearColor& OutColor, FString& OutHex6)
	{
		FString Hex = Input.TrimStartAndEnd();
		if (Hex.StartsWith(TEXT("#")))
		{
			Hex.RightChopInline(1);
		}
		else if (Hex.StartsWith(TEXT("0x"), ESearchCase::IgnoreCase))
		{
			Hex.RightChopInline(2);
		}

		if (Hex.Len() == 3)
		{
			FString Expanded;
			Expanded.Reserve(6);
			for (const TCHAR Character : Hex)
			{
				Expanded.AppendChar(Character);
				Expanded.AppendChar(Character);
			}
			Hex = MoveTemp(Expanded);
		}
		if (Hex.Len() != 6)
		{
			return false;
		}
		for (const TCHAR Character : Hex)
		{
			const bool bHexDigit = (Character >= TEXT('0') && Character <= TEXT('9'))
				|| (Character >= TEXT('a') && Character <= TEXT('f'))
				|| (Character >= TEXT('A') && Character <= TEXT('F'));
			if (!bHexDigit)
			{
				return false;
			}
		}

		Hex.ToUpperInline();
		OutColor = FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
		OutHex6 = MoveTemp(Hex);
		return true;
	}
}

TSharedRef<SWidget> UMyBondageLifeColorPickerWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"));
	}

	// 只有纯 C++ 类才自建布局；蓝图子类（WBP_ColorPicker）以蓝图布局为准。
	const bool bPureCPP = GetClass() == UMyBondageLifeColorPickerWidget::StaticClass();
	if (bPureCPP && !IsDesignTime() && WidgetTree && !bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}

	return Super::RebuildWidget();
}

void UMyBondageLifeColorPickerWidget::BuildLayout()
{
	UCanvasPanel* Canvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!Canvas)
	{
		Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("ColorPickerRoot"));
		WidgetTree->RootWidget = Canvas;
	}
	Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// 设计版资产根节点是 Border：运行时包一层固定尺寸的卡片，避免铺满整个屏幕。
	if (WidgetTree->RootWidget == RootPanel && RootPanel)
	{
		UCanvasPanel* Wrapper = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("ColorPickerCanvas"));
		WidgetTree->RootWidget = Wrapper;
		USizeBox* Card = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ColorPickerCard"));
		Card->SetWidthOverride(420.0f);
		Card->SetHeightOverride(360.0f);
		if (UCanvasPanelSlot* CardSlot = Wrapper->AddChildToCanvas(Card))
		{
			CardSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			CardSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			CardSlot->SetAutoSize(true);
		}
		Card->AddChild(RootPanel);
		Canvas = Wrapper;
	}
	RootPanel = Cast<UBorder>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Root")));
	if (!RootPanel)
	{
		RootPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("W_ColorPicker_Root"));
		RootPanel->SetBrushColor(FLinearColor(0.08f, 0.08f, 0.1f, 0.96f));
		if (UCanvasPanelSlot* PanelSlot = Canvas->AddChildToCanvas(RootPanel))
		{
			PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			PanelSlot->SetSize(FVector2D(420.0f, 360.0f));
		}

		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		RootPanel->SetContent(Column);

		UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("W_ColorPicker_Title"));
		Title->SetText(FText::FromString(TEXT("\u67D3\u8272")));
		Column->AddChildToVerticalBox(Title);

		PreviewImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("W_ColorPicker_Preview"));
		USizeBox* PreviewSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		PreviewSize->SetWidthOverride(120.0f);
		PreviewSize->SetHeightOverride(80.0f);
		PreviewSize->AddChild(PreviewImage);
		Column->AddChildToVerticalBox(PreviewSize);
	}

	UVerticalBox* Column = Cast<UVerticalBox>(RootPanel ? RootPanel->GetContent() : nullptr);

	// 采纳 WBP 里已有的控件（设计版调色板），否则下面的 if 分支会自建。
	if (!HueSlider) { HueSlider = Cast<USlider>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Hue"))); }
	if (!SaturationSlider) { SaturationSlider = Cast<USlider>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Saturation"))); }
	if (!ValueSlider) { ValueSlider = Cast<USlider>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Value"))); }
	if (!HexBox) { HexBox = Cast<UEditableTextBox>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Hex"))); }
	if (!PreviewImage) { PreviewImage = Cast<UImage>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Preview"))); }

	auto AddRow = [this, Column](const FString& Label, TFunction<UWidget*(UWidgetTree*)> MakeWidget)
	{
		if (!Column)
		{
			return;
		}
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UTextBlock* Caption = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Caption->SetText(FText::FromString(Label));
		if (UHorizontalBoxSlot* CaptionSlot = Row->AddChildToHorizontalBox(Caption))
		{
			CaptionSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
			CaptionSlot->SetVerticalAlignment(VAlign_Center);
		}
		if (UWidget* Control = MakeWidget(WidgetTree))
		{
			if (UHorizontalBoxSlot* ControlSlot = Row->AddChildToHorizontalBox(Control))
			{
				ControlSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			}
		}
		Column->AddChildToVerticalBox(Row);
	};

	if (!HueSlider)
	{
		HueSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(), TEXT("W_ColorPicker_Hue"));
		HueSlider->SetMinValue(0.0f);
		HueSlider->SetMaxValue(1.0f);
		AddRow(TEXT("H"), [this](UWidgetTree*) -> UWidget* { return HueSlider; });
		HueSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHueChanged);
	}
	if (!SaturationSlider)
	{
		SaturationSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(), TEXT("W_ColorPicker_Saturation"));
		SaturationSlider->SetMinValue(0.0f);
		SaturationSlider->SetMaxValue(1.0f);
		AddRow(TEXT("S"), [this](UWidgetTree*) -> UWidget* { return SaturationSlider; });
		SaturationSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleSaturationChanged);
	}
	if (!ValueSlider)
	{
		ValueSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(), TEXT("W_ColorPicker_Value"));
		ValueSlider->SetMinValue(0.0f);
		ValueSlider->SetMaxValue(1.0f);
		AddRow(TEXT("V"), [this](UWidgetTree*) -> UWidget* { return ValueSlider; });
		ValueSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleValueChanged);
	}
	if (!HexBox)
	{
		HexBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("W_ColorPicker_Hex"));
		HexBox->SetHintText(FText::FromString(TEXT("#RRGGBB")));
		AddRow(TEXT("#"), [this](UWidgetTree*) -> UWidget* { return HexBox; });
		HexBox->OnTextCommitted.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHexCommitted);
		HexBox->OnTextChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHexChanged);

	// 无论滑块/文本框是自建还是从 WBP 接管，都统一绑定，避免接管时不响应拖动。
	if (HueSlider) { HueSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHueChanged); }
	if (SaturationSlider) { SaturationSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleSaturationChanged); }
	if (ValueSlider) { ValueSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleValueChanged); }
	if (HexBox)
	{
		HexBox->SetIsReadOnly(false);
		HexBox->OnTextCommitted.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHexCommitted);
		HexBox->OnTextChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHexChanged);
	}
	}

	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	if (Column)
	{
		Column->AddChildToVerticalBox(Buttons);
	}

	auto AddFlatButton = [this](const FString& Caption, const FName& Name) -> UButton*
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Text->SetText(FText::FromString(Caption));
		Text->SetJustification(ETextJustify::Center);
		Button->AddChild(Text);
		return Button;
	};

	if (!ConfirmButton)
	{
		ConfirmButton = AddFlatButton(TEXT("\u786E\u8BA4"), TEXT("W_ColorPicker_Confirm"));
		if (UHorizontalBoxSlot* ButtonSlot = Buttons->AddChildToHorizontalBox(ConfirmButton))
		{
			ButtonSlot->SetPadding(FMargin(4.0f));
			ButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
		ConfirmButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleConfirmClicked);
	}
	if (!CancelButton)
	{
		CancelButton = AddFlatButton(TEXT("\u53D6\u6D88"), TEXT("W_ColorPicker_Cancel"));
		if (UHorizontalBoxSlot* ButtonSlot = Buttons->AddChildToHorizontalBox(CancelButton))
		{
			ButtonSlot->SetPadding(FMargin(4.0f));
			ButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
		CancelButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleCancelClicked);
	}

	RefreshPreview();
	// Sliders / text box / buttons are adopted when designed, otherwise created above.
	auto EnsureSlider = [this, Canvas](const TCHAR* Name, float MaxValue) -> USlider*
	{
		if (USlider* Designed = Cast<USlider>(WidgetTree->FindWidget(Name)))
		{
			return Designed;
		}
		return nullptr;
	};

	HueSlider = EnsureSlider(TEXT("W_ColorPicker_Hue"), 360.0f);
	SaturationSlider = EnsureSlider(TEXT("W_ColorPicker_Saturation"), 1.0f);
	ValueSlider = EnsureSlider(TEXT("W_ColorPicker_Value"), 1.0f);
	HexBox = Cast<UEditableTextBox>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Hex")));
	ConfirmButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Confirm")));
	CancelButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Cancel")));
	CloseButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Close")));

	if (HueSlider)
	{
		HueSlider->SetValue(Hue / 360.0f);

	// 色相条用真实彩虹渐变（/Game/UI/Textures/T_HueBar）
	if (HueSlider)
	{
		if (UTexture2D* HueTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Textures/T_HueBar.T_HueBar")))
		{
			FSliderStyle HueStyle = HueSlider->GetWidgetStyle();
			HueStyle.SetNormalBarImage(FSlateBrush());
			HueStyle.NormalBarImage.SetResourceObject(HueTexture);
			HueStyle.NormalBarImage.ImageSize = FVector2D(256.0f, 16.0f);
			HueStyle.NormalBarImage.DrawAs = ESlateBrushDrawType::Image;
			HueStyle.HoveredBarImage = HueStyle.NormalBarImage;
			HueStyle.DisabledBarImage = HueStyle.NormalBarImage;
			HueSlider->SetWidgetStyle(HueStyle);
		}
	}
		HueSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHueChanged);
	}
	if (SaturationSlider)
	{
		SaturationSlider->SetValue(Saturation);
		SaturationSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleSaturationChanged);
	}
	if (ValueSlider)
	{
		ValueSlider->SetValue(Brightness);
		ValueSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleValueChanged);
	}
	if (HexBox)
	{
		HexBox->OnTextCommitted.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHexCommitted);
		HexBox->OnTextChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHexChanged);

	// 无论滑块/文本框是自建还是从 WBP 接管，都统一绑定，避免接管时不响应拖动。
	if (HueSlider) { HueSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHueChanged); }
	if (SaturationSlider) { SaturationSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleSaturationChanged); }
	if (ValueSlider) { ValueSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleValueChanged); }
	if (HexBox)
	{
		HexBox->OnTextCommitted.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHexCommitted);
		HexBox->OnTextChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHexChanged);
	}
	}
	if (ConfirmButton)
	{
		ConfirmButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleConfirmClicked);
	}
	if (CancelButton)
	{
		CancelButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleCancelClicked);
	}
	if (CloseButton)
	{
		CloseButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleCloseClicked);
	}
}

void UMyBondageLifeColorPickerWidget::OpenForColor(int32 InSlot, int32 InChannel, const FString& HexColor)
{
	EnsureWidgetsBound();

	PickerSlot = InSlot;
	PickerChannel = InChannel;
	FLinearColor Color;
	FString Hex6;
	if (!ParseHexColor(HexColor, Color, Hex6))
	{
		Color = FLinearColor::White;
	}
	ApplyColorFromHex(Color, true);
	SetVisibility(ESlateVisibility::Visible);
}

void UMyBondageLifeColorPickerWidget::ClosePicker()
{
	SetVisibility(ESlateVisibility::Collapsed);
}

void UMyBondageLifeColorPickerWidget::RefreshPreview(bool bUpdateHexText)
{
	const FLinearColor Color = PendingColor;

	if (PreviewImage)
	{
		// 只改颜色，保留 WBP 里配置的 Brush（例如 Rounded Box / 图片）。
		PreviewImage->SetBrushTintColor(FSlateColor(Color));
		PreviewImage->SetColorAndOpacity(FLinearColor::White);
	}
	if (HexBox && bUpdateHexText)
	{
		const bool bWasUpdatingHex = bUpdatingHex;
		bUpdatingHex = true;
		HexBox->SetText(FText::FromString(Color.ToFColor(true).ToHex().LeftChop(2)));
		bUpdatingHex = bWasUpdatingHex;
	}
}

void UMyBondageLifeColorPickerWidget::ApplyColorFromHex(const FLinearColor& Color, bool bUpdateHexText)
{
	const FLinearColor Hsv = Color.LinearRGBToHSV();
	Hue = Hsv.R;
	Saturation = Hsv.G;
	Brightness = Hsv.B;
	PendingColor = Color;

	bUpdatingSliders = true;
	if (HueSlider)
	{
		HueSlider->SetValue(Hue / 360.0f);
		LastHueValue = HueSlider->GetValue();
	}
	if (SaturationSlider)
	{
		SaturationSlider->SetValue(Saturation);
		LastSatValue = SaturationSlider->GetValue();
	}
	if (ValueSlider)
	{
		ValueSlider->SetValue(Brightness);
		LastValValue = ValueSlider->GetValue();
	}
	bUpdatingSliders = false;

	RefreshPreview(bUpdateHexText);
}

void UMyBondageLifeColorPickerWidget::HandleHueChanged(float Value)
{
	if (bUpdatingSliders) { return; }
	LastHueValue = Value;
	float Min = 0.0f, Max = 1.0f;
	if (HueSlider) { Min = HueSlider->GetMinValue(); Max = HueSlider->GetMaxValue(); }
	const float Norm = (Max - Min) > KINDA_SMALL_NUMBER ? FMath::Clamp((Value - Min) / (Max - Min), 0.0f, 1.0f) : FMath::Clamp(Value, 0.0f, 1.0f);
	Hue = Norm * 360.0f;
	PendingColor = FLinearColor::MakeFromHSV8(static_cast<uint8>(FMath::Clamp(Hue, 0.0f, 360.0f) / 360.0f * 255.0f), static_cast<uint8>(FMath::Clamp(Saturation, 0.0f, 1.0f) * 255.0f), static_cast<uint8>(FMath::Clamp(Brightness, 0.0f, 1.0f) * 255.0f));
	RefreshPreview();
}

void UMyBondageLifeColorPickerWidget::HandleSaturationChanged(float Value)
{
	if (bUpdatingSliders) { return; }
	LastSatValue = Value;
	float Min = 0.0f, Max = 1.0f;
	if (SaturationSlider) { Min = SaturationSlider->GetMinValue(); Max = SaturationSlider->GetMaxValue(); }
	Saturation = (Max - Min) > KINDA_SMALL_NUMBER ? FMath::Clamp((Value - Min) / (Max - Min), 0.0f, 1.0f) : FMath::Clamp(Value, 0.0f, 1.0f);
	PendingColor = FLinearColor::MakeFromHSV8(static_cast<uint8>(FMath::Clamp(Hue, 0.0f, 360.0f) / 360.0f * 255.0f), static_cast<uint8>(FMath::Clamp(Saturation, 0.0f, 1.0f) * 255.0f), static_cast<uint8>(FMath::Clamp(Brightness, 0.0f, 1.0f) * 255.0f));
	RefreshPreview();
}

void UMyBondageLifeColorPickerWidget::HandleValueChanged(float Value)
{
	if (bUpdatingSliders) { return; }
	LastValValue = Value;
	float Min = 0.0f, Max = 1.0f;
	if (ValueSlider) { Min = ValueSlider->GetMinValue(); Max = ValueSlider->GetMaxValue(); }
	Brightness = (Max - Min) > KINDA_SMALL_NUMBER ? FMath::Clamp((Value - Min) / (Max - Min), 0.0f, 1.0f) : FMath::Clamp(Value, 0.0f, 1.0f);
	PendingColor = FLinearColor::MakeFromHSV8(static_cast<uint8>(FMath::Clamp(Hue, 0.0f, 360.0f) / 360.0f * 255.0f), static_cast<uint8>(FMath::Clamp(Saturation, 0.0f, 1.0f) * 255.0f), static_cast<uint8>(FMath::Clamp(Brightness, 0.0f, 1.0f) * 255.0f));
	RefreshPreview();
}

void UMyBondageLifeColorPickerWidget::HandleHexCommitted(const FText& Text, ETextCommit::Type CommitType)
{
	if (bUpdatingHex)
	{
		return;
	}

	FLinearColor Color;
	FString Hex6;
	if (ParseHexColor(Text.ToString(), Color, Hex6))
	{
		ApplyColorFromHex(Color, false);
	}
	else if (HexBox)
	{
		// Reject invalid input: restore the last valid colour instead of saving garbage.
		const bool bWasUpdatingHex = bUpdatingHex;
		bUpdatingHex = true;
		HexBox->SetText(FText::FromString(PendingColor.ToFColor(true).ToHex().LeftChop(2)));
		bUpdatingHex = bWasUpdatingHex;
	}
}

void UMyBondageLifeColorPickerWidget::HandleConfirmClicked()
{
	FLinearColor InputColor;
	FString InputHex6;
	const bool bHasValidInput = HexBox
		&& ParseHexColor(HexBox->GetText().ToString(), InputColor, InputHex6);
	if (bHasValidInput)
	{
		ApplyColorFromHex(InputColor, false);
	}
	else if (HexBox)
	{
		const bool bWasUpdatingHex = bUpdatingHex;
		bUpdatingHex = true;
		HexBox->SetText(FText::FromString(PendingColor.ToFColor(true).ToHex().LeftChop(2)));
		bUpdatingHex = bWasUpdatingHex;
	}

	const FString Hex6 = bHasValidInput
		? InputHex6
		: PendingColor.ToFColor(true).ToHex().LeftChop(2);
	const FString Hex = FString::Printf(TEXT("#%s"), *Hex6);
	const int32 ChosenSlotId = PickerSlot;
	const int32 ChosenChannelId = PickerChannel;

	ClosePicker();
	OnColorCommitted.Broadcast(ChosenSlotId, ChosenChannelId, Hex);
}

void UMyBondageLifeColorPickerWidget::HandleCancelClicked()
{
	ClosePicker();
	OnColorCancelled.Broadcast();
}

void UMyBondageLifeColorPickerWidget::HandleCloseClicked()
{
	HandleCancelClicked();
}

void UMyBondageLifeColorPickerWidget::HandleHexChanged(const FText& Text)
{
	if (bUpdatingHex)
	{
		return;
	}

	FLinearColor Color;
	FString Hex6;
	if (!ParseHexColor(Text.ToString(), Color, Hex6))
	{
		return;
	}
	ApplyColorFromHex(Color, false);
}

void UMyBondageLifeColorPickerWidget::EnsureWidgetsBound()
{
	if (!WidgetTree)
	{
		return;
	}

	if (!HueSlider) { HueSlider = Cast<USlider>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Hue"))); }
	if (!SaturationSlider) { SaturationSlider = Cast<USlider>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Saturation"))); }
	if (!ValueSlider) { ValueSlider = Cast<USlider>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Value"))); }
	if (!HexBox) { HexBox = Cast<UEditableTextBox>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Hex"))); }
	if (!PreviewImage) { PreviewImage = Cast<UImage>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Preview"))); }
	if (!ConfirmButton) { ConfirmButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Confirm"))); }
	if (!CancelButton) { CancelButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_ColorPicker_Cancel"))); }

	if (HueSlider)
	{
		HueSlider->SetMinValue(0.0f);
		HueSlider->SetMaxValue(1.0f);
		HueSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHueChanged);
	}
	if (SaturationSlider)
	{
		SaturationSlider->SetMinValue(0.0f);
		SaturationSlider->SetMaxValue(1.0f);
		SaturationSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleSaturationChanged);
	}
	if (ValueSlider)
	{
		ValueSlider->SetMinValue(0.0f);
		ValueSlider->SetMaxValue(1.0f);
		ValueSlider->OnValueChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleValueChanged);
	}
	if (HexBox)
	{
		HexBox->SetIsReadOnly(false);
		HexBox->OnTextCommitted.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHexCommitted);
		HexBox->OnTextChanged.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleHexChanged);
	}
	if (ConfirmButton) { ConfirmButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleConfirmClicked); }
	if (CancelButton) { CancelButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeColorPickerWidget::HandleCancelClicked); }
}

void UMyBondageLifeColorPickerWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (GetVisibility() != ESlateVisibility::Visible || bUpdatingSliders)
	{
		return;
	}

	if (!HueSlider && !SaturationSlider && !ValueSlider)
	{
		return;
	}

	bool bChanged = false;

	if (HueSlider)
	{
		const float Min = HueSlider->GetMinValue();
		const float Max = HueSlider->GetMaxValue();
		const float Value = HueSlider->GetValue();
		if (!FMath::IsNearlyEqual(Value, LastHueValue, 0.001f))
		{
			LastHueValue = Value;
			const float Norm = (Max - Min) > KINDA_SMALL_NUMBER ? FMath::Clamp((Value - Min) / (Max - Min), 0.0f, 1.0f) : FMath::Clamp(Value, 0.0f, 1.0f);
			Hue = Norm * 360.0f;
			bChanged = true;
		}
	}
	if (SaturationSlider)
	{
		const float Min = SaturationSlider->GetMinValue();
		const float Max = SaturationSlider->GetMaxValue();
		const float Value = SaturationSlider->GetValue();
		if (!FMath::IsNearlyEqual(Value, LastSatValue, 0.001f))
		{
			LastSatValue = Value;
			Saturation = (Max - Min) > KINDA_SMALL_NUMBER ? FMath::Clamp((Value - Min) / (Max - Min), 0.0f, 1.0f) : FMath::Clamp(Value, 0.0f, 1.0f);
			bChanged = true;
		}
	}
	if (ValueSlider)
	{
		const float Min = ValueSlider->GetMinValue();
		const float Max = ValueSlider->GetMaxValue();
		const float Value = ValueSlider->GetValue();
		if (!FMath::IsNearlyEqual(Value, LastValValue, 0.001f))
		{
			LastValValue = Value;
			Brightness = (Max - Min) > KINDA_SMALL_NUMBER ? FMath::Clamp((Value - Min) / (Max - Min), 0.0f, 1.0f) : FMath::Clamp(Value, 0.0f, 1.0f);
			bChanged = true;
		}
	}

	if (bChanged)
	{
		PendingColor = FLinearColor::MakeFromHSV8(
			static_cast<uint8>(FMath::Clamp(Hue, 0.0f, 360.0f) / 360.0f * 255.0f),
			static_cast<uint8>(FMath::Clamp(Saturation, 0.0f, 1.0f) * 255.0f),
			static_cast<uint8>(FMath::Clamp(Brightness, 0.0f, 1.0f) * 255.0f));
		RefreshPreview();
	}
}

void UMyBondageLifeColorPickerWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 蓝图子类的控件树此时才可用：接管并按名字绑定。
	EnsureWidgetsBound();
}
