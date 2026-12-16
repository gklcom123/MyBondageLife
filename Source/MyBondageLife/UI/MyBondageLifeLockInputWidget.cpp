// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeLockInputWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "MyBondageLife.h"

namespace
{
	constexpr int32 MaxDurationHours = 9999;

	bool ReadDurationField(UEditableTextBox& Input, int32 Maximum, int32& Value)
	{
		Value = 0;
		Input.ClearError();
		const FString Text = Input.GetText().ToString().TrimStartAndEnd();
		for (TCHAR Character : Text)
		{
			if (Character < TEXT('0') || Character > TEXT('9'))
			{
				Input.SetError(FText::FromString(TEXT("\u8BF7\u8F93\u5165\u6574\u6570")));
				return false;
			}
			Value = Value * 10 + (Character - TEXT('0'));
			if (Value > Maximum)
			{
				Input.SetError(FText::FromString(FString::Printf(TEXT("\u8303\u56F4 0\u2013%d"), Maximum)));
				return false;
			}
		}
		return true;
	}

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
}

TSharedRef<SWidget> UMyBondageLifeLockInputWidget::RebuildWidget()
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

void UMyBondageLifeLockInputWidget::BuildLayout()
{
	InputTitle = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Input_Title")));
	InputHint = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Input_Hint")));
	InputBox = Cast<UEditableTextBox>(WidgetTree->FindWidget(TEXT("W_Input_Box")));
	HoursInput = Cast<UEditableTextBox>(WidgetTree->FindWidget(TEXT("W_Input_Box_h")));
	MinutesInput = Cast<UEditableTextBox>(WidgetTree->FindWidget(TEXT("W_Input_Box_m")));
	SecondsInput = Cast<UEditableTextBox>(WidgetTree->FindWidget(TEXT("W_Input_Box_s")));
	OkButton = FindButtonIn(WidgetTree->FindWidget(TEXT("W_Input_Ok")));
	CancelButton = FindButtonIn(WidgetTree->FindWidget(TEXT("W_Input_Cancel")));

	if (!InputBox)
	{
		UVerticalBox* Column = Cast<UVerticalBox>(WidgetTree->RootWidget);
		if (!Column)
		{
			Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LockInputRoot"));
			if (WidgetTree->RootWidget)
			{
				if (UPanelWidget* ExistingRoot = Cast<UPanelWidget>(WidgetTree->RootWidget))
				{
					ExistingRoot->AddChild(Column);
				}
			}
			else
			{
				WidgetTree->RootWidget = Column;
			}
		}

		InputBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("W_Input_Box"));
		Column->AddChildToVerticalBox(InputBox);
	}

	if (IsValid(OkButton))
	{
		OkButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeLockInputWidget::HandleOk);
	}
	if (IsValid(CancelButton))
	{
		CancelButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeLockInputWidget::HandleCancel);
	}

	SetVisibility(ESlateVisibility::Collapsed);
	OnLayoutBuilt();
}

void UMyBondageLifeLockInputWidget::OpenFor(int32 InLockType, int32 InSlotIndex)
{
	LockType = InLockType;
	SlotIndex = InSlotIndex;

	const bool bPassword = LockType == 4 || LockType == 104;
	const bool bShowDurationFields = !bPassword && HoursInput && MinutesInput && SecondsInput;

	if (InputTitle)
	{
		InputTitle->SetText(FText::FromString(bPassword
			? TEXT("\u8F93\u5165\u5BC6\u7801")
			: TEXT("\u8F93\u5165\u65F6\u957F")));
	}
	if (InputHint)
	{
		InputHint->SetText(FText::FromString(bPassword
			? TEXT("4~8 \u4F4D\u7EAF\u6570\u5B57")
			: bShowDurationFields
				? TEXT("\u8BF7\u5206\u522B\u8F93\u5165\u65F6\u3001\u5206\u3001\u79D2")
				: TEXT("\u683C\u5F0F \u65F6:\u5206:\u79D2\uFF0C\u4F8B\u5982 01:30:00")));
	}
	for (UEditableTextBox* Field : { HoursInput.Get(), MinutesInput.Get(), SecondsInput.Get() })
	{
		if (Field)
		{
			Field->SetVisibility(bShowDurationFields ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
			Field->ClearError();
			Field->SetText(FText::GetEmpty());
		}
	}
	if (InputBox)
	{
		InputBox->SetVisibility(bShowDurationFields ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		InputBox->SetHintText(FText::FromString(bPassword ? TEXT("0000") : TEXT("HH:MM:SS")));
		InputBox->SetText(FText::GetEmpty());
	}

	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Slot))
	{
		CanvasSlot->SetZOrder(300);
	}

	SetVisibility(ESlateVisibility::Visible);
}

void UMyBondageLifeLockInputWidget::CloseInput()
{
	SetVisibility(ESlateVisibility::Collapsed);
}

void UMyBondageLifeLockInputWidget::HandleOk()
{
	FString Text;
	if ((LockType == 2 || LockType == 5) && HoursInput && MinutesInput && SecondsInput)
	{
		int32 Hours = 0;
		int32 Minutes = 0;
		int32 Seconds = 0;
		const bool bHoursValid = ReadDurationField(*HoursInput, MaxDurationHours, Hours);
		const bool bMinutesValid = ReadDurationField(*MinutesInput, 59, Minutes);
		const bool bSecondsValid = ReadDurationField(*SecondsInput, 59, Seconds);
		if (!bHoursValid || !bMinutesValid || !bSecondsValid)
		{
			return;
		}
		const int32 TotalSeconds = Hours * 3600 + Minutes * 60 + Seconds;
		if (TotalSeconds == 0 || TotalSeconds > MaxDurationHours * 3600)
		{
			SecondsInput->SetError(FText::FromString(FString::Printf(
				TEXT("\u65F6\u957F\u987B\u5927\u4E8E 0 \u79D2\u4E14\u4E0D\u8D85\u8FC7 %d \u5C0F\u65F6"), MaxDurationHours)));
			return;
		}
		Text = FString::FromInt(TotalSeconds);
	}
	else if (InputBox)
	{
		Text = InputBox->GetText().ToString().TrimStartAndEnd();
	}
	CloseInput();
	OnConfirmed.Broadcast(LockType, Text);
}

void UMyBondageLifeLockInputWidget::HandleCancel()
{
	CloseInput();
	OnCancelled.Broadcast();
}
