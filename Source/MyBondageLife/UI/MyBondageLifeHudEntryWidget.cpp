// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeHudEntryWidget.h"
#include "MyBondageLifeUIStyle.h"

#include "Blueprint/WidgetTree.h"
#include "MyBondageLife.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Engine/Texture2D.h"
#include "MyBondageLifePlayerController.h"

namespace
{
	struct FEntryStyle
	{
		const TCHAR* Icon;
		const TCHAR* Caption;
	};

	FEntryStyle StyleFor(EMyBondageLifeHudEntryAction Action)
	{
		switch (Action)
		{
		case EMyBondageLifeHudEntryAction::Message:
			return { TEXT("/Game/2DAssest/UI/UI_Message.UI_Message"), TEXT("\u6D88\u606F\u901A\u77E5\uFF08Q\uFF09") };
		case EMyBondageLifeHudEntryAction::FriendList:
			return { TEXT("/Game/2DAssest/UI/UI_FriendIcon.UI_FriendIcon"), TEXT("\u597D\u53CB\u5217\u8868\uFF08V\uFF09") };
		case EMyBondageLifeHudEntryAction::Wardrobe:
			return { TEXT("/Game/2DAssest/UI/UI_Wardrobe.UI_Wardrobe"), TEXT("\u8863\u67DC\uFF08B\uFF09") };
		case EMyBondageLifeHudEntryAction::Emote:
			return { TEXT("/Game/2DAssest/UI/UI_Emote.UI_Emote"), TEXT("\u8868\u60C5\u52A8\u4F5C\uFF08Z\uFF09") };
		case EMyBondageLifeHudEntryAction::Remote:
			return { TEXT("/Game/2DAssest/UI/UI_Remote.UI_Remote"), TEXT("\u9065\u63A7\u5668\uFF08M\uFF09") };
		default:
			return { TEXT("/Game/2DAssest/UI/UI_HeadIcon.UI_HeadIcon"), TEXT("\u4E2A\u4EBA\u4FE1\u606F\uFF08C\uFF09") };

		}
	}
}

TSharedRef<SWidget> UMyBondageLifeHudEntryWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"));
	}

	// The tree must exist *before* Super builds the slate widget, otherwise a root that we
	// create afterwards never reaches the screen (that is why the entries were invisible).
	if (!IsDesignTime() && WidgetTree)
	{
		BuildTree();
	}

	TSharedRef<SWidget> BuiltWidget = Super::RebuildWidget();

	if (!IsDesignTime() && WidgetTree && !bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();

		// 让控件本身不吞点击：只有按钮可点。
		SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	return BuiltWidget;
}


void UMyBondageLifeHudEntryWidget::BuildTree()
{
	// Shrink-wrapped root: the widget's own size is exactly its content (icon + caption).
	UVerticalBox* Column = Cast<UVerticalBox>(WidgetTree->RootWidget);
	if (Column)
	{
		return;
	}

	Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("HudEntryRoot"));
	WidgetTree->RootWidget = Column;

	USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("W_Entry"));
	IconSize->SetWidthOverride(56.0f);
	IconSize->SetHeightOverride(56.0f);
	if (UVerticalBoxSlot* IconSlot = Column->AddChildToVerticalBox(IconSize))
	{
		IconSlot->SetHorizontalAlignment(HAlign_Center);
	}

	UOverlay* IconOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	IconSize->AddChild(IconOverlay);

	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	{
		FButtonStyle Transparent;
		Transparent.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;
		Transparent.Hovered.DrawAs = ESlateBrushDrawType::NoDrawType;
		Transparent.Pressed.DrawAs = ESlateBrushDrawType::NoDrawType;
		Transparent.Disabled.DrawAs = ESlateBrushDrawType::NoDrawType;
		Button->SetStyle(Transparent);
	}
	IconOverlay->AddChildToOverlay(Button);

	UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("W_Icon"));
	Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
	IconOverlay->AddChildToOverlay(Icon);

	// Small dot (14px) pinned to the icon's top-right corner.
	USizeBox* DotSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	DotSize->SetWidthOverride(14.0f);
	DotSize->SetHeightOverride(14.0f);
	if (UOverlaySlot* DotSlot = IconOverlay->AddChildToOverlay(DotSize))
	{
		DotSlot->SetHorizontalAlignment(HAlign_Right);
		DotSlot->SetVerticalAlignment(VAlign_Top);
		DotSlot->SetPadding(FMargin(0.0f, -2.0f, -2.0f, 0.0f));
	}
	UImage* Dot = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("W_RedDot"));
	Dot->SetVisibility(ESlateVisibility::Collapsed);
	DotSize->AddChild(Dot);

	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("W_Label"));
	Label->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Label->SetJustification(ETextJustify::Center);
	Label->SetShadowOffset(FVector2D(1.0f, 1.0f));
	Label->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
	{
		FSlateFontInfo LabelFont = Label->GetFont();
		LabelFont.Size = 12;
		LabelFont.FontObject = MyBondageLifeUI::LoadUIFont();
		Label->SetFont(LabelFont);
	}
	if (UVerticalBoxSlot* LabelSlot = Column->AddChildToVerticalBox(Label))
	{
		LabelSlot->SetHorizontalAlignment(HAlign_Center);
	}
}

void UMyBondageLifeHudEntryWidget::BuildLayout()
{
	EntryButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Entry")));
	EntryIcon = Cast<UImage>(WidgetTree->FindWidget(TEXT("W_Icon")));
	EntryLabel = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Label")));
	RedDot = Cast<UImage>(WidgetTree->FindWidget(TEXT("W_RedDot")));

	if (EntryButton)
	{
		EntryButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeHudEntryWidget::HandleClicked);
	}

	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr)
	{
		Account->OnNotificationsChanged.AddUniqueDynamic(this, &UMyBondageLifeHudEntryWidget::HandleNotificationsChanged);
	}

	RefreshAppearance();
	HandleNotificationsChanged();
}

void UMyBondageLifeHudEntryWidget::SetEntryKind(EMyBondageLifeHudEntryAction InAction)
{
	Action = InAction;
	RefreshAppearance();
	HandleNotificationsChanged();
}

void UMyBondageLifeHudEntryWidget::RefreshAppearance()
{
	const FEntryStyle Style = StyleFor(Action);

	UE_LOG(LogMyBondageLife, Log, TEXT("HudEntry: action=%d icon=%s label=%s"),
		static_cast<int32>(Action),
		EntryIcon ? TEXT("yes") : TEXT("no"),
		EntryLabel ? TEXT("yes") : TEXT("no"));

	if (EntryLabel)
	{
		EntryLabel->SetText(FText::FromString(Style.Caption));
	}

	if (EntryIcon)
	{
		if (UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, Style.Icon))
		{
			EntryIcon->SetBrushFromTexture(Texture, true);
			EntryIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			EntryIcon->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (RedDot)
	{
		if (UTexture2D* DotTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/2DAssest/UI/UI_Redpoint.UI_Redpoint")))
		{
			RedDot->SetBrushFromTexture(DotTexture, true);
		}
	}
}

void UMyBondageLifeHudEntryWidget::SetRedDotVisible(bool bVisible)
{
	if (RedDot)
	{
		RedDot->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UMyBondageLifeHudEntryWidget::HandleNotificationsChanged()
{
	if (Action != EMyBondageLifeHudEntryAction::Message)
	{
		return;
	}

	int32 Count = 0;
	if (const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr)
	{
		Count = Account->GetPendingNotificationCount();
	}

	SetRedDotVisible(Count > 0);
}

void UMyBondageLifeHudEntryWidget::HandleClicked()
{
	AMyBondageLifePlayerController* Controller = Cast<AMyBondageLifePlayerController>(GetOwningPlayer());
	if (!Controller)
	{
		return;
	}

	switch (Action)
	{
	case EMyBondageLifeHudEntryAction::Message:
		Controller->ToggleMessageCenter();
		break;
	case EMyBondageLifeHudEntryAction::FriendList:
		Controller->ToggleFriendList();
		break;
	case EMyBondageLifeHudEntryAction::Wardrobe:
		Controller->ToggleWardrobe();
		break;
	case EMyBondageLifeHudEntryAction::Remote:
		Controller->ToggleRemote();
		break;
	default:
		Controller->TogglePlayerInfo();
		break;
	}
}

void UMyBondageLifeHudEntryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 设计/代码混用的控件树在第一帧才稳定，这里兜底应用一次样式。
	if (!bAppliedOnce)
	{
		bAppliedOnce = true;
		RefreshAppearance();
		HandleNotificationsChanged();
	}
}
