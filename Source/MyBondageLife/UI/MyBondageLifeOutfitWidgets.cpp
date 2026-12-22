// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeOutfitWidgets.h"


#include "UI/MyBondageLifeUIStyle.h"
#include "Core/MyBondageLifeRestraintCatalog.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "UI/MyBondageLifeOutfitItemWidget.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Core/MyBondageLifeOutfitCatalog.h"
#include "Core/MyBondageLifeHandItemCatalog.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "MyBondageLife.h"
#include "Engine/Texture2D.h"
#include "TimerManager.h"

namespace
{
	static void ApplyPickerFont(UTextBlock* Label, int32 Size)
	{
		if (!Label) { return; }
		FSlateFontInfo Font = Label->GetFont();
		Font.Size = Size;
		Font.FontObject = MyBondageLifeUI::LoadUIFont();
		Label->SetFont(Font);
	}

	UButton* MakeFlatButton(UWidgetTree* Tree, const FString& Caption, UTextBlock*& OutLabel)
	{
		UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass());
		OutLabel = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		OutLabel->SetText(FText::FromString(Caption));
		OutLabel->SetJustification(ETextJustify::Center);

		// 统一字体。
	{
		FSlateFontInfo LabelFont = OutLabel->GetFont();
		LabelFont.Size = 20;
		LabelFont.FontObject = MyBondageLifeUI::LoadUIFont();
		OutLabel->SetFont(LabelFont);
	}

		Button->AddChild(OutLabel);
		return Button;
	}
}

// ---------------------------------------------------------------------------
// Slots
// ---------------------------------------------------------------------------

TSharedRef<SWidget> UMyBondageLifeOutfitSlotsWidget::RebuildWidget()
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

void UMyBondageLifeOutfitSlotsWidget::BuildLayout()
{
	SlotButtons.Reset();
	SlotIcons.Reset();
	SlotLabels.Reset();

	UCanvasPanel* Canvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!Canvas)
	{
		Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("OutfitSlotsRoot"));
		WidgetTree->RootWidget = Canvas;
	}
	Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	const float CellSize = 96.0f;
	const float StepX = 112.0f;
	const float StepY = 140.0f;

	for (int32 SlotIndex = 0; SlotIndex < FMyBondageLifeOutfitCatalog::SlotCount; ++SlotIndex)
	{
		const FString Suffix = FString::Printf(TEXT("_%d"), SlotIndex);
		UButton* Button = Cast<UButton>(WidgetTree->FindWidget(*(FString(TEXT("W_OutfitSlotButton")) + Suffix)));

		if (Button)
		{
			// Designed slot: adopt its own icon/label, never reposition anything.
			SlotButtons.Add(Button);
			SlotIcons.Add(Cast<UImage>(WidgetTree->FindWidget(*(FString(TEXT("W_OutfitIcon")) + Suffix))));
			UTextBlock* AdoptedLabel = Cast<UTextBlock>(WidgetTree->FindWidget(*(FString(TEXT("W_OutfitLabel")) + Suffix)));
			if (!AdoptedLabel)
			{
				TArray<UWidget*> AllWidgets;
				WidgetTree->GetAllWidgets(AllWidgets);
				for (UWidget* Candidate : AllWidgets)
				{
					UTextBlock* Text = Cast<UTextBlock>(Candidate);
					if (Text && Text->GetFName() == *(FString(TEXT("W_OutfitLabel")) + Suffix))
					{
						AdoptedLabel = Text;
						break;
					}
				}
			}
			SlotLabels.Add(AdoptedLabel);
		}
		else
		{
			// Generated slot: one cell with a button, icon and caption.
			USizeBox* Cell = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			Cell->SetWidthOverride(CellSize);
			Cell->SetHeightOverride(CellSize);
			if (UCanvasPanelSlot* CellSlot = Canvas->AddChildToCanvas(Cell))
			{
				const int32 Column = SlotIndex % 6;
				const int32 Row = SlotIndex / 6;
				CellSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
				CellSlot->SetPosition(FVector2D(16.0f + Column * StepX, 16.0f + Row * StepY));
				CellSlot->SetSize(FVector2D(CellSize, CellSize));
			}

			Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
			Cell->AddChild(Button);

			UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), *(FString(TEXT("W_OutfitIcon")) + Suffix));
			Button->AddChild(Icon);

			UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *(FString(TEXT("W_OutfitLabel")) + Suffix));
			Label->SetText(FText::FromString(FMyBondageLifeOutfitCatalog::GetSlotName(SlotIndex)));
			Label->SetJustification(ETextJustify::Center);
			if (UCanvasPanelSlot* LabelSlot = Canvas->AddChildToCanvas(Label))
			{
				const int32 Column = SlotIndex % 6;
				const int32 Row = SlotIndex / 6;
				LabelSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
				LabelSlot->SetPosition(FVector2D(16.0f + Column * StepX, 16.0f + Row * StepY + CellSize + 4.0f));
				LabelSlot->SetSize(FVector2D(StepX, 22.0f));
			}

			SlotButtons.Add(Button);
			SlotIcons.Add(Icon);
			SlotLabels.Add(Label);
		}

		for (int32 Channel = 1; Channel <= 3; ++Channel)
		{
			const FString ColorName = FString::Printf(TEXT("W_ChangeColor_%d_%d"), SlotIndex, Channel);
			if (UButton* ColorButton = Cast<UButton>(WidgetTree->FindWidget(*ColorName)))
			{
				ColorButtons.Add(ColorName, ColorButton);
				ColorButton->SetVisibility(ESlateVisibility::Collapsed);

				UMyBondageLifeOutfitColorProxy* ColorProxy = NewObject<UMyBondageLifeOutfitColorProxy>(this);
				ColorProxy->Owner = this;
				ColorProxy->Slot = SlotIndex;
				ColorProxy->Channel = Channel;
				ColorProxies.Add(ColorProxy);
				ColorButton->OnClicked.AddUniqueDynamic(ColorProxy, &UMyBondageLifeOutfitColorProxy::HandleClicked);
			}
		}

		UMyBondageLifeOutfitSlotProxy* Proxy = NewObject<UMyBondageLifeOutfitSlotProxy>(this);
		Proxy->Owner = this;
		Proxy->Slot = SlotIndex;
		ClickProxies.Add(Proxy);
		Button->OnClicked.AddUniqueDynamic(Proxy, &UMyBondageLifeOutfitSlotProxy::HandleClicked);
	}

	HandItemButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_HandItemButton")));
	HandItemIcon = Cast<UImage>(WidgetTree->FindWidget(TEXT("W_HandItemIcon")));
	HandItemName = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_HandItem_Name")));
	if (HandItemButton)
	{
		HandItemButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeOutfitSlotsWidget::HandleHandItemClicked);
	}
}

void UMyBondageLifeOutfitSlotsWidget::RefreshSlots(const TMap<int32, FString>& Equipped)
{
	PendingEquipped = Equipped;
	bHasPending = true;

	if (!bLayoutBuilt || !WidgetTree)
	{
		return;
	}

	FMyBondageLifeOutfitCatalog::EnsureLoaded();

	TArray<UWidget*> AllWidgets;
	WidgetTree->GetAllWidgets(AllWidgets);

	auto IsUnder = [](UWidget* Widget, UWidget* Root)
	{
		for (UWidget* Parent = Widget ? Widget->GetParent() : nullptr; Parent; Parent = Parent->GetParent())
		{
			if (Parent == Root)
			{
				return true;
			}
		}
		return false;
	};

	for (int32 SlotIndex = 0; SlotIndex < FMyBondageLifeOutfitCatalog::SlotCount; ++SlotIndex)
	{
		UWidget* Button = SlotButtons.IsValidIndex(SlotIndex) ? SlotButtons[SlotIndex].Get() : nullptr;
		if (!Button)
		{
			continue;
		}

		const FString* ItemId = Equipped.Find(SlotIndex);
		const FMyBondageLifeOutfitItem* Item = (ItemId && !ItemId->IsEmpty())
			? FMyBondageLifeOutfitCatalog::Find(FName(**ItemId))
			: nullptr;

		UTexture2D* Texture = Item ? Item->Icon.LoadSynchronous() : nullptr;

		const FString SlotSuffix = FString::Printf(TEXT("_%d"), SlotIndex);
		UImage* SlotImage = Cast<UImage>(WidgetTree->FindWidget(*(FString(TEXT("W_Offitcon")) + SlotSuffix)));
		if (!SlotImage)
		{
			SlotImage = Cast<UImage>(WidgetTree->FindWidget(*(FString(TEXT("W_OutfitIcon")) + SlotSuffix)));
		}
		if (!SlotImage)
		{
			// 命名可能被复制成重复名：按名字后缀排序后按槽位序号取图。
			TArray<UImage*> Candidates;
			for (UWidget* Candidate : AllWidgets)
			{
				UImage* Image = Cast<UImage>(Candidate);
				if (!Image)
				{
					continue;
				}
				const FString ImageName = Image->GetName();
				if (ImageName.StartsWith(TEXT("W_Offitcon")) || ImageName.StartsWith(TEXT("W_OutfitIcon")))
				{
					Candidates.Add(Image);
				}
			}
			Candidates.Sort([](const UImage& A, const UImage& B)
			{
				return A.GetName() < B.GetName();
			});
			if (Candidates.IsValidIndex(SlotIndex))
			{
				SlotImage = Candidates[SlotIndex];
			}
		}

		UTextBlock* SlotText = Cast<UTextBlock>(WidgetTree->FindWidget(*(FString(TEXT("W_OutfitLabel")) + SlotSuffix)));
		if (!SlotText)
		{
			SlotText = Cast<UTextBlock>(WidgetTree->FindWidget(*(FString(TEXT("W_SlotLabel")) + SlotSuffix)));
		}
		const FString Caption = Item && !Item->Name.IsEmpty()
			? Item->Name
			: FMyBondageLifeOutfitCatalog::GetSlotName(SlotIndex);

		// The designed tree uses several spellings (W_Offitcon_N / W_OutfitIcon_N /
		// W_SlotLabel_N), so every descendant of this slot button is inspected.
		for (UWidget* Candidate : AllWidgets)
		{
			if (!Candidate || !IsUnder(Candidate, Button))
			{
				continue;
			}

			if (UImage* Image = Cast<UImage>(Candidate))
			{
				if (Texture)
				{
					Image->SetBrushFromTexture(Texture, true);
				}
			}
			else if (UTextBlock* Text = Cast<UTextBlock>(Candidate))
			{
				Text->SetText(FText::FromString(Caption));
			}
		}

		UE_LOG(LogMyBondageLife, Log, TEXT("OutfitSlot %d: image=%s texture=%s"),
			SlotIndex, SlotImage ? *SlotImage->GetName() : TEXT("none"),
			Texture ? *Texture->GetName() : TEXT("none"));

		const int32 ColorMask = Item ? FMyBondageLifeOutfitCatalog::GetColorChannelMask(Item->ItemId) : 0;
		for (int32 Channel = 1; Channel <= 3; ++Channel)
		{
			const FString ColorName = FString::Printf(TEXT("W_ChangeColor_%d_%d"), SlotIndex, Channel);
			if (TObjectPtr<UButton>* FoundButton = ColorButtons.Find(ColorName))
			{
				UButton* ColorButton = FoundButton->Get();
				if (!ColorButton)
				{
					continue;
				}
				ColorButton->SetVisibility(Item ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
				ColorButton->SetIsEnabled(Item && (ColorMask & (1 << (Channel - 1))) != 0);
			}
		}

		// 设计版里图标/文字与按钮同级（兄弟节点），按名字直接写入。
		if (SlotImage)
		{
			if (Texture)
			{
				SlotImage->SetBrushFromTexture(Texture, true);
			}
			else
			{
				SlotImage->SetBrushFromTexture(FMyBondageLifeRestraintCatalog::LoadEmptySlotIcon(), true);
			}
		}
		if (SlotText)
		{
			SlotText->SetText(FText::FromString(Caption));
		}

		// Fallback: the caption sometimes lives outside the button in the designed tree.
		if (SlotLabels.IsValidIndex(SlotIndex) && SlotLabels[SlotIndex])
		{
			SlotLabels[SlotIndex]->SetText(FText::FromString(Caption));
		}
	}
}

void UMyBondageLifeOutfitSlotsWidget::HandleSlotClicked(int32 InSlot)
{
	OnSlotClicked.Broadcast(InSlot);
}

void UMyBondageLifeOutfitSlotsWidget::RefreshHandItem(const FString& ItemId)
{
	const FMyBondageLifeHandItem* Item = ItemId.IsEmpty()
		? nullptr : FMyBondageLifeHandItemCatalog::Find(FName(*ItemId));

	if (HandItemName)
	{
		HandItemName->SetText(FText::FromString(Item ? Item->Name : FString()));
	}
	if (HandItemIcon)
	{
		UTexture2D* Icon = Item ? Item->Icon.LoadSynchronous() : nullptr;
		if (Icon)
		{
			HandItemIcon->SetBrushFromTexture(Icon, true);
			HandItemIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			HandItemIcon->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UMyBondageLifeOutfitSlotsWidget::SetHandItemButtonEnabled(bool bEnabled)
{
	if (HandItemButton)
	{
		HandItemButton->SetIsEnabled(bEnabled);
	}
}

void UMyBondageLifeOutfitSlotsWidget::HandleHandItemClicked()
{
	OnHandItemClicked.Broadcast();
}

// ---------------------------------------------------------------------------
// Picker
// ---------------------------------------------------------------------------

TSharedRef<SWidget> UMyBondageLifeOutfitPickerWidget::RebuildWidget()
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

void UMyBondageLifeOutfitPickerWidget::BuildLayout()
{
	PickerPanel = Cast<UBorder>(WidgetTree->FindWidget(TEXT("W_Picker_Panel")));
	if (!PickerPanel)
	{
		PickerPanel = Cast<UBorder>(WidgetTree->FindWidget(TEXT("W_OutfitPicker_Panel")));
	}
	PickerTitle = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Picker_Title")));
	if (!PickerTitle)
	{
		PickerTitle = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_OutfitPicker_Title")));
	}
	PickerList = Cast<UPanelWidget>(WidgetTree->FindWidget(TEXT("W_OutfitPicker_List")));
	PickerUGrid = Cast<UUniformGridPanel>(WidgetTree->FindWidget(TEXT("W_Picker_UGrid")));
	UE_LOG(LogMyBondageLife, Log, TEXT("OutfitPicker: panel=%d title=%d ugrid=%d list=%d"),
		PickerPanel ? 1 : 0, PickerTitle ? 1 : 0, PickerUGrid ? 1 : 0, PickerList ? 1 : 0);
	RemoveButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Picker_Remove")));
	if (!RemoveButton)
	{
		RemoveButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_OutfitPicker_Remove")));
	}
	UButton* CancelButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Picker_Cancel")));
	if (!CancelButton)
	{
		CancelButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_OutfitPicker_Cancel")));
	}

	if (!PickerPanel && !PickerUGrid)
	{
		// 没有设计版面板时自己搭一个，否则点击槽位看不到任何东西。
		UCanvasPanel* PickerRoot = Cast<UCanvasPanel>(WidgetTree->RootWidget);
		if (!PickerRoot)
		{
			PickerRoot = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("OutfitPickerRoot"));
			WidgetTree->RootWidget = PickerRoot;
		}
		PickerRoot->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		PickerPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("W_OutfitPicker_Panel"));
		PickerPanel->SetBrushColor(FLinearColor(0.08f, 0.08f, 0.1f, 0.95f));
		if (UCanvasPanelSlot* PanelSlot = PickerRoot->AddChildToCanvas(PickerPanel))
		{
			PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			PanelSlot->SetSize(FVector2D(420.0f, 520.0f));
		}

		UVerticalBox* PanelBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		PickerPanel->SetContent(PanelBox);

		PickerTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("W_OutfitPicker_Title"));
		ApplyPickerFont(PickerTitle, 24);
		if (UVerticalBoxSlot* TitleSlot = PanelBox->AddChildToVerticalBox(PickerTitle))
		{
			TitleSlot->SetPadding(FMargin(12.0f, 10.0f, 12.0f, 8.0f));
		}

		UVerticalBox* ListBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("W_OutfitPicker_List"));
		PickerList = ListBox;
		if (UVerticalBoxSlot* ListSlot = PanelBox->AddChildToVerticalBox(ListBox))
		{
			ListSlot->SetPadding(FMargin(12.0f, 0.0f, 12.0f, 8.0f));
			ListSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}

		RemoveButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("W_OutfitPicker_Remove"));
		UTextBlock* RemoveLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		RemoveLabel->SetText(FText::FromString(TEXT("脱下")));
		ApplyPickerFont(RemoveLabel, 20);
		RemoveButton->AddChild(RemoveLabel);
		if (UVerticalBoxSlot* RemoveSlot = PanelBox->AddChildToVerticalBox(RemoveButton))
		{
			RemoveSlot->SetPadding(FMargin(12.0f, 0.0f, 12.0f, 6.0f));
		}

		UButton* OwnCancel = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("W_OutfitPicker_Cancel"));
		UTextBlock* CancelLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		CancelLabel->SetText(FText::FromString(TEXT("取消")));
		ApplyPickerFont(CancelLabel, 20);
		OwnCancel->AddChild(CancelLabel);
		if (UVerticalBoxSlot* CancelSlot = PanelBox->AddChildToVerticalBox(OwnCancel))
		{
			CancelSlot->SetPadding(FMargin(12.0f, 0.0f, 12.0f, 10.0f));
		}

		OwnCancel->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeOutfitPickerWidget::HandleCancelClicked);
	}

	if (PickerPanel)
	{
		PickerPanel->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (RemoveButton)
	{
		RemoveButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeOutfitPickerWidget::HandleRemoveClicked);
	}
	if (CancelButton)
	{
		CancelButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeOutfitPickerWidget::HandleCancelClicked);
	}
}

void UMyBondageLifeOutfitPickerWidget::OpenForSlot(int32 InSlot, const TMap<int32, FString>& Equipped)
{
	OpenForAccountSlot(InSlot, Equipped, FString());
}

void UMyBondageLifeOutfitPickerWidget::OpenForAccountSlot(int32 InSlot, const TMap<int32, FString>& Equipped,
	const FString& InViewAccount)
{
	PickerSlot = InSlot;
	ViewAccount = InViewAccount;
	if (PickerTitle && ResolvedPickerTitle.IsEmpty()) { ResolvedPickerTitle = PickerTitle->GetText(); }
	const FString* Current = Equipped.Find(InSlot);
	EquippedItemId = Current ? *Current : FString();
	if (auto* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>())
	{
		Account->OnTargetOutfitOwnershipChanged.RemoveAll(this);
		Account->OnTargetOutfitOwnershipChanged.AddUObject(this, &UMyBondageLifeOutfitPickerWidget::HandleTargetOwnershipChanged);
		Account->OnShopChanged.AddUniqueDynamic(this, &UMyBondageLifeOutfitPickerWidget::HandleOwnOwnershipChanged);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(OwnershipPollTimer);
		if (!ViewAccount.IsEmpty())
		{
			World->GetTimerManager().SetTimer(OwnershipPollTimer, this, &UMyBondageLifeOutfitPickerWidget::RefreshTargetOwnership, 5.0f, true);
		}
	}

	RefreshContents();

	if (PickerPanel)
	{
		PickerPanel->SetVisibility(ESlateVisibility::Visible);
	}
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	RefreshTargetOwnership();
}

void UMyBondageLifeOutfitPickerWidget::RefreshTargetOwnership()
{
	if (IsVisible())
	{
		if (auto* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->RefreshOutfitOwnershipForAccount(ViewAccount);
		}
	}
}

void UMyBondageLifeOutfitPickerWidget::HandleTargetOwnershipChanged(const FString& Owner)
{
	if (IsVisible() && ViewAccount.Equals(Owner, ESearchCase::IgnoreCase))
	{
		RefreshContents();
	}
}

void UMyBondageLifeOutfitPickerWidget::HandleOwnOwnershipChanged()
{
	if (IsVisible() && ViewAccount.IsEmpty()) { RefreshContents(); }
}

void UMyBondageLifeOutfitPickerWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(OwnershipPollTimer); }
	if (auto* GI = GetGameInstance())
	{
		if (auto* Account = GI->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->OnTargetOutfitOwnershipChanged.RemoveAll(this);
			Account->OnShopChanged.RemoveDynamic(this, &UMyBondageLifeOutfitPickerWidget::HandleOwnOwnershipChanged);
		}
	}
	Super::NativeDestruct();
}

void UMyBondageLifeOutfitPickerWidget::ClosePicker()
{
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(OwnershipPollTimer); }
	if (!PickerPanel && !PickerUGrid)
	{
		// 没有设计版面板时自己搭一个，否则点击槽位看不到任何东西。
		UCanvasPanel* PickerRoot = Cast<UCanvasPanel>(WidgetTree->RootWidget);
		if (!PickerRoot)
		{
			PickerRoot = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("OutfitPickerRoot"));
			WidgetTree->RootWidget = PickerRoot;
		}
		PickerRoot->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		PickerPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("W_OutfitPicker_Panel"));
		PickerPanel->SetBrushColor(FLinearColor(0.08f, 0.08f, 0.1f, 0.95f));
		if (UCanvasPanelSlot* PanelSlot = PickerRoot->AddChildToCanvas(PickerPanel))
		{
			PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			PanelSlot->SetSize(FVector2D(420.0f, 520.0f));
		}

		UVerticalBox* PanelBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		PickerPanel->SetContent(PanelBox);

		PickerTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("W_OutfitPicker_Title"));
		ApplyPickerFont(PickerTitle, 24);
		if (UVerticalBoxSlot* TitleSlot = PanelBox->AddChildToVerticalBox(PickerTitle))
		{
			TitleSlot->SetPadding(FMargin(12.0f, 10.0f, 12.0f, 8.0f));
		}

		UVerticalBox* ListBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("W_OutfitPicker_List"));
		PickerList = ListBox;
		if (UVerticalBoxSlot* ListSlot = PanelBox->AddChildToVerticalBox(ListBox))
		{
			ListSlot->SetPadding(FMargin(12.0f, 0.0f, 12.0f, 8.0f));
			ListSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}

		RemoveButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("W_OutfitPicker_Remove"));
		UTextBlock* RemoveLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		RemoveLabel->SetText(FText::FromString(TEXT("脱下")));
		ApplyPickerFont(RemoveLabel, 20);
		RemoveButton->AddChild(RemoveLabel);
		if (UVerticalBoxSlot* RemoveSlot = PanelBox->AddChildToVerticalBox(RemoveButton))
		{
			RemoveSlot->SetPadding(FMargin(12.0f, 0.0f, 12.0f, 6.0f));
		}

		UButton* OwnCancel = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("W_OutfitPicker_Cancel"));
		UTextBlock* CancelLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		CancelLabel->SetText(FText::FromString(TEXT("取消")));
		ApplyPickerFont(CancelLabel, 20);
		OwnCancel->AddChild(CancelLabel);
		if (UVerticalBoxSlot* CancelSlot = PanelBox->AddChildToVerticalBox(OwnCancel))
		{
			CancelSlot->SetPadding(FMargin(12.0f, 0.0f, 12.0f, 10.0f));
		}

		OwnCancel->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeOutfitPickerWidget::HandleCancelClicked);
	}

	// 关掉时清空动态生成的格子，避免旧 World / 撤销栈继续引用这些控件。
	if (PickerList) { PickerList->ClearChildren(); }
	if (PickerUGrid) { PickerUGrid->ClearChildren(); }
	ItemWidgets.Reset();
	ItemProxies.Reset();

	if (PickerPanel)
	{
		PickerPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	SetVisibility(ESlateVisibility::Collapsed);
}

void UMyBondageLifeOutfitPickerWidget::RefreshContents()
{
	if (!PickerList && !PickerUGrid)
	{
		return;
	}

	if (PickerList) { PickerList->ClearChildren(); }
	if (PickerUGrid) { PickerUGrid->ClearChildren(); }
	ItemProxies.Reset();
	ItemWidgets.Reset();

	const UMyBondageLifeAccountSubsystem* ShopAccount = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (PickerTitle)
	{
		const bool bWaiting = !ViewAccount.IsEmpty() && (!ShopAccount || !ShopAccount->HasOutfitOwnershipForAccount(ViewAccount));
		PickerTitle->SetText(bWaiting ? FText::FromString(TEXT("正在读取对方的衣物拥有列表…")) : ResolvedPickerTitle);
	}

	auto Items = FMyBondageLifeOutfitCatalog::GetItemsForSlot(PickerSlot);
	// Preserve data table order within each ownership group.
	if (ShopAccount)
	{
		Items.StableSort([this, ShopAccount](const FMyBondageLifeOutfitItem& A, const FMyBondageLifeOutfitItem& B)
		{
			return ShopAccount->OwnsOutfitForAccount(ViewAccount, A.ItemId)
				&& !ShopAccount->OwnsOutfitForAccount(ViewAccount, B.ItemId);
		});
	}
	int32 Index = 0;
	for (const FMyBondageLifeOutfitItem* Item : Items)
	{
		if (!Item)
		{
			continue;
		}

		const FString DisplayName = Item->Name.IsEmpty() ? Item->ItemId.ToString() : Item->Name;
		const bool bOwned = ShopAccount && ShopAccount->OwnsOutfitForAccount(ViewAccount, Item->ItemId);
		if (Item->bShowInOwn && (!ShopAccount || !bOwned))
		{
			continue;
		}

		if (PickerUGrid)
		{
			UClass* ItemClass = LoadClass<UMyBondageLifeOutfitItemWidget>(nullptr,
				TEXT("/Game/UI/WBP_OutfitItem.WBP_OutfitItem_C"));
			if (!ItemClass)
			{
				ItemClass = UMyBondageLifeOutfitItemWidget::StaticClass();
			}
			UMyBondageLifeOutfitItemWidget* ItemWidget = CreateWidget<UMyBondageLifeOutfitItemWidget>(this, ItemClass);
			if (ItemWidget)
			{
				ItemWidget->SetupItem(Item->ItemId, DisplayName, bOwned, Item->Icon.LoadSynchronous());
				ItemWidget->OnPicked.AddUniqueDynamic(this, &UMyBondageLifeOutfitPickerWidget::HandleItemPicked);
				if (UUniformGridSlot* GridSlot = PickerUGrid->AddChildToUniformGrid(ItemWidget))
				{
					GridSlot->SetRow(Index / 9);
					GridSlot->SetColumn(Index % 9);
					GridSlot->SetHorizontalAlignment(HAlign_Center);
					GridSlot->SetVerticalAlignment(VAlign_Center);
				}
				ItemWidgets.Add(ItemWidget);
			}
			++Index;
			continue;
		}

		UTextBlock* Label = nullptr;
		UButton* Button = MakeFlatButton(WidgetTree, DisplayName, Label);
		Button->SetIsEnabled(bOwned);
		if (!bOwned && Label)
		{
			Label->SetText(FText::FromString(DisplayName + TEXT("（未购买）")));
			Label->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.10f, 0.10f, 1.0f)));
		}

		const FString ItemId = Item->ItemId.ToString();
		UMyBondageLifeOutfitItemProxy* Proxy = NewObject<UMyBondageLifeOutfitItemProxy>(this);
		Proxy->Owner = this;
		Proxy->ItemId = ItemId;
		ItemProxies.Add(Proxy);
		Button->OnClicked.AddUniqueDynamic(Proxy, &UMyBondageLifeOutfitItemProxy::HandleClicked);

		if (PickerList)
		{
			PickerList->AddChild(Button);
		}
	}

	if (RemoveButton)
	{
		RemoveButton->SetVisibility(EquippedItemId.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
}

void UMyBondageLifeOutfitPickerWidget::ChooseItem(const FString& ItemId)
{
	// 未购买的付费服装不允许穿戴（列表已置灰，这里再兜底一次）。
	const auto* ShopAccount = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!IsVisible() || !ShopAccount || !ShopAccount->OwnsOutfitForAccount(ViewAccount, FName(*ItemId)))
	{
		return;
	}

	ChosenItemId = ItemId;
	const int32 ChosenSlot = PickerSlot;
	ClosePicker();
	OnItemChosen.Broadcast(ChosenSlot);
}

void UMyBondageLifeOutfitPickerWidget::HandleRemoveClicked()
{
	const int32 RemovedSlot = PickerSlot;
	ClosePicker();
	OnRemoveChosen.Broadcast(RemovedSlot);
}

void UMyBondageLifeOutfitPickerWidget::HandleCancelClicked()
{
	ClosePicker();
}

void UMyBondageLifeOutfitSlotProxy::HandleClicked()
{
	if (Owner)
	{
		Owner->HandleSlotClicked(Slot);
	}
}

void UMyBondageLifeOutfitItemProxy::HandleClicked()
{
	if (Owner)
	{
		Owner->ChooseItem(ItemId);
	}
}




void UMyBondageLifeOutfitSlotsWidget::SetViewAccount(const FString& InAccount)
{
	ViewAccount = InAccount;

	if (const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr)
	{
		const TMap<int32, FString> Equipped = ViewAccount.IsEmpty()
			? Account->GetEquippedOutfits()
			: Account->GetOutfitsForAccount(ViewAccount);

		RefreshSlots(Equipped);
	}
}
void UMyBondageLifeOutfitColorProxy::HandleClicked()
{
	if (Owner)
	{
		Owner->HandleColorClicked(Slot, Channel);
	}
}

void UMyBondageLifeOutfitSlotsWidget::HandleColorClicked(int32 SlotIndex, int32 Channel)
{
	OnColorRequested.Broadcast(SlotIndex, Channel);
}


void UMyBondageLifeOutfitPickerWidget::HandleItemPicked(FName ItemId)
{
	ChooseItem(ItemId.ToString());
}
