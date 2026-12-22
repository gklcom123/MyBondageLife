// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeHandItemWidgets.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Core/MyBondageLifeHandItemCatalog.h"
#include "Engine/Texture2D.h"
#include "MyBondageLife.h"

void UMyBondageLifeHandItemWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (WidgetTree)
	{
		if (!Button)
		{
			Button = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_BtnImg")));
			if (Button)
			{
				Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeHandItemWidget::HandleButtonClicked);
			}
		}
		if (!NameText)
		{
			NameText = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Name")));
		}
	}
}

void UMyBondageLifeHandItemWidget::SetupItem(FName InItemId, const FString& DisplayName, UTexture2D* Icon)
{
	ItemId = InItemId;

	if (WidgetTree)
	{
		if (!Button)
		{
			Button = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_BtnImg")));
			if (Button)
			{
				Button->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeHandItemWidget::HandleButtonClicked);
			}
		}
		if (!NameText)
		{
			NameText = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Name")));
		}
	}

	if (NameText)
	{
		NameText->SetText(FText::FromString(DisplayName));
	}
	if (Button)
	{
		Button->SetIsEnabled(true);
	}
	if (Icon)
	{
		ApplyIcon(Icon);
	}
}

void UMyBondageLifeHandItemWidget::ApplyIcon(UTexture2D* Icon)
{
	if (!Icon)
	{
		return;
	}

	// WBP_HandItem was duplicated from WBP_OutfitItem and carries a custom
	// RefreshImage(Icon) event. Prefer it when present so its designed style is kept.
	if (UFunction* Refresh = FindFunction(TEXT("RefreshImage")))
	{
		struct FRefreshImageParams
		{
			UTexture2D* Icon = nullptr;
		};
		if (Refresh->ParmsSize == sizeof(FRefreshImageParams))
		{
			FRefreshImageParams Params{ Icon };
			ProcessEvent(Refresh, &Params);
			return;
		}
	}

	if (!Button)
	{
		return;
	}

	FSlateBrush ImageBrush;
	ImageBrush.SetResourceObject(Icon);
	ImageBrush.DrawAs = ESlateBrushDrawType::Image;
	ImageBrush.Tiling = ESlateBrushTileType::NoTile;
	ImageBrush.ImageSize = FVector2D(Icon->GetSizeX(), Icon->GetSizeY());

	FButtonStyle Style = Button->GetStyle();
	Style.SetNormal(ImageBrush);
	Style.SetHovered(ImageBrush);
	Style.SetPressed(ImageBrush);
	Button->SetStyle(Style);
}

void UMyBondageLifeHandItemWidget::HandleButtonClicked()
{
	OnPicked.Broadcast(ItemId);
}

TSharedRef<SWidget> UMyBondageLifeHandItemPickerWidget::RebuildWidget()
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

void UMyBondageLifeHandItemPickerWidget::BuildLayout()
{
	PickerPanel = Cast<UWidget>(WidgetTree->FindWidget(TEXT("W_Picker_Panel")));
	PickerTitle = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Picker_Title")));
	PickerUGrid = Cast<UUniformGridPanel>(WidgetTree->FindWidget(TEXT("W_Picker_UGrid")));
	RemoveButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Picker_Remove")));
	CancelButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Picker_Cancel")));

	if (PickerTitle)
	{
		PickerTitle->SetText(FText::FromString(TEXT("\u9009\u62E9\u624B\u6301\u7269\u54C1")));
	}
	if (RemoveButton)
	{
		RemoveButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeHandItemPickerWidget::HandleRemoveClicked);
	}
	if (CancelButton)
	{
		CancelButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeHandItemPickerWidget::HandleCancelClicked);
	}

	if (!PickerUGrid)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("HandItemPicker: W_Picker_UGrid not found."));
	}
	ClosePicker();
}

void UMyBondageLifeHandItemPickerWidget::OpenPicker(const FString& InCurrentItemId)
{
	CurrentItemId = InCurrentItemId;
	ChosenItemId.Reset();

	if (!bLayoutBuilt)
	{
		BuildLayout();
	}
	if (PickerPanel)
	{
		PickerPanel->SetVisibility(ESlateVisibility::Visible);
	}
	SetVisibility(ESlateVisibility::Visible);
	RefreshContents();
}

void UMyBondageLifeHandItemPickerWidget::ClosePicker()
{
	if (PickerUGrid)
	{
		PickerUGrid->ClearChildren();
	}
	ItemWidgets.Reset();

	if (PickerPanel)
	{
		PickerPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	SetVisibility(ESlateVisibility::Collapsed);
}

void UMyBondageLifeHandItemPickerWidget::RefreshContents()
{
	if (!PickerUGrid)
	{
		return;
	}

	PickerUGrid->ClearChildren();
	ItemWidgets.Reset();

	UClass* ItemClass = LoadClass<UMyBondageLifeHandItemWidget>(nullptr,
		TEXT("/Game/UI/WBP_HandItem.WBP_HandItem_C"));
	if (!ItemClass)
	{
		ItemClass = UMyBondageLifeHandItemWidget::StaticClass();
	}

	int32 Index = 0;
	for (const FMyBondageLifeHandItem& Item : FMyBondageLifeHandItemCatalog::GetItems())
	{
		UMyBondageLifeHandItemWidget* ItemWidget = CreateWidget<UMyBondageLifeHandItemWidget>(this, ItemClass);
		if (!ItemWidget)
		{
			continue;
		}

		const FString DisplayName = Item.Name.IsEmpty() ? Item.ItemId.ToString() : Item.Name;
		ItemWidget->SetupItem(Item.ItemId, DisplayName, Item.Icon.LoadSynchronous());
		ItemWidget->OnPicked.AddUniqueDynamic(this, &UMyBondageLifeHandItemPickerWidget::HandleItemPicked);
		if (UUniformGridSlot* GridSlot = PickerUGrid->AddChildToUniformGrid(ItemWidget))
		{
			GridSlot->SetRow(Index / 9);
			GridSlot->SetColumn(Index % 9);
			GridSlot->SetHorizontalAlignment(HAlign_Center);
			GridSlot->SetVerticalAlignment(VAlign_Center);
		}
		ItemWidgets.Add(ItemWidget);
		++Index;
	}

	if (RemoveButton)
	{
		RemoveButton->SetVisibility(CurrentItemId.IsEmpty()
			? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
}

void UMyBondageLifeHandItemPickerWidget::HandleItemPicked(FName ItemId)
{
	if (!IsVisible())
	{
		return;
	}
	if (!FMyBondageLifeHandItemCatalog::Find(ItemId))
	{
		return;
	}

	ChosenItemId = ItemId.ToString();
	ClosePicker();
	OnItemChosen.Broadcast(ItemId);
}

void UMyBondageLifeHandItemPickerWidget::HandleRemoveClicked()
{
	if (!IsVisible())
	{
		return;
	}
	ClosePicker();
	OnRemoveChosen.Broadcast();
}

void UMyBondageLifeHandItemPickerWidget::HandleCancelClicked()
{
	ClosePicker();
}
