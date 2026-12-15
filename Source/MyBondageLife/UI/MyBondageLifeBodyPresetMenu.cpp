// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeBodyPresetMenu.h"

#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "MyBondageLife.h"

namespace
{
	using EAction = EMyBondageLifeBodyPresetAction;

	struct FRowAction
	{
		const TCHAR* WidgetPrefix;
		EAction Action;
	};

	constexpr FRowAction RowActions[] = {
		{TEXT("W_Row_Save"), EAction::Save},
		{TEXT("W_Row_Load"), EAction::Apply},
		{TEXT("W_Row_Clear"), EAction::Clear},
	};

	template <typename T>
	T* Find(UUserWidget* Widget, const TCHAR* Name)
	{
		return Cast<T>(Widget->GetWidgetFromName(FName(Name)));
	}

	UUserWidget* CreatePopup(APlayerController* Player, const TCHAR* ClassPath)
	{
		if (UClass* WidgetClass = LoadClass<UUserWidget>(nullptr, ClassPath))
		{
			return CreateWidget<UUserWidget>(Player, WidgetClass);
		}
		return nullptr;
	}

	FString RowWidgetName(const TCHAR* Prefix, int32 Slot)
	{
		return FString::Printf(TEXT("%s_%d"), Prefix, Slot);
	}
}

void UMyBondageLifeBodyPresetRowClick::Click()
{
	if (UMyBondageLifeBodyPresetMenu* Owner = Menu.Get())
	{
		Owner->OpenAction(Slot, Action);
	}
}

bool UMyBondageLifeBodyPresetMenu::Open(APlayerController* Player, TFunction<void()> OnClose,
	TFunction<bool()> InAreHandsRestrained)
{
	UGameInstance* GameInstance = Player ? Player->GetGameInstance() : nullptr;
	Account = GameInstance ? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account.IsValid() || !Account->IsLoggedIn())
	{
		return false;
	}

	MenuWidget = CreatePopup(Player, TEXT("/Game/UI/WBP_SaveBodyMenu.WBP_SaveBodyMenu_C"));
	if (!MenuWidget)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Body presets: WBP_SaveBodyMenu could not be loaded."));
		return false;
	}

	UButton* CloseButton = Find<UButton>(MenuWidget, TEXT("W_Menu_Close"));
	if (!CloseButton)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Body presets: W_Menu_Close is missing or isn't a button."));
		MenuWidget = nullptr;
		return false;
	}
	CloseButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeBodyPresetMenu::CloseMenu);

	for (int32 Slot = 0; Slot < UMyBondageLifeAccountSubsystem::BodyPresetSlotCount; ++Slot)
	{
		for (const FRowAction& Row : RowActions)
		{
			const FString ButtonName = RowWidgetName(Row.WidgetPrefix, Slot);
			if (UButton* Button = Find<UButton>(MenuWidget, *ButtonName))
			{
				UMyBondageLifeBodyPresetRowClick* Click = NewObject<UMyBondageLifeBodyPresetRowClick>(this);
				Click->Menu = this;
				Click->Slot = Slot;
				Click->Action = Row.Action;
				RowClicks.Add(Click);
				Button->OnClicked.AddUniqueDynamic(Click, &UMyBondageLifeBodyPresetRowClick::Click);
			}
			else
			{
				UE_LOG(LogMyBondageLife, Warning, TEXT("Body presets: %s is missing or isn't a button."), *ButtonName);
			}
		}
	}

	OnClosed = MoveTemp(OnClose);
	AreHandsRestrained = MoveTemp(InAreHandsRestrained);
	if (AreHandsRestrained)
	{
		if (UTextBlock* Title = Find<UTextBlock>(MenuWidget, TEXT("W_Menu_Title")))
		{
			Title->SetText(FText::FromString(TEXT("存储衣物配置")));
		}
		bHandsRestrained = AreHandsRestrained();
		Player->GetWorldTimerManager().SetTimer(HandsRestrictionTimer, this,
			&UMyBondageLifeBodyPresetMenu::RefreshHandsRestriction, 0.1f, true);
	}
	MenuWidget->AddToViewport(280);
	LoadSlots();
	return true;
}

void UMyBondageLifeBodyPresetMenu::LoadSlots()
{
	Names.Reset();
	RefreshRows();
	Account->ListPresets(static_cast<bool>(AreHandsRestrained), [WeakThis = TWeakObjectPtr<UMyBondageLifeBodyPresetMenu>(this)](
		const TArray<FString>& LoadedNames, const FText& Error)
	{
		UMyBondageLifeBodyPresetMenu* Self = WeakThis.Get();
		if (Self && Self->MenuWidget)
		{
			Self->Names = LoadedNames;
			Self->SlotListError = Error;
			Self->RefreshRows(Error);
		}
	});
}

void UMyBondageLifeBodyPresetMenu::RefreshRows(const FText& ListError)
{
	for (int32 Slot = 0; Slot < UMyBondageLifeAccountSubsystem::BodyPresetSlotCount; ++Slot)
	{
		const bool bLoaded = Names.IsValidIndex(Slot);
		const bool bOccupied = bLoaded && !Names[Slot].IsEmpty();
		if (UTextBlock* Label = Find<UTextBlock>(MenuWidget, *RowWidgetName(TEXT("W_Row_Name"), Slot)))
		{
			if (bLoaded)
			{
				Label->SetText(bOccupied ? FText::FromString(Names[Slot]) : FText::FromString(TEXT("暂未存储")));
			}
			else
			{
				Label->SetText(ListError.IsEmpty() ? FText::FromString(TEXT("读取中…")) : ListError);
			}
		}

		for (const FRowAction& Row : RowActions)
		{
			if (UButton* Button = Find<UButton>(MenuWidget, *RowWidgetName(Row.WidgetPrefix, Slot)))
			{
				Button->SetIsEnabled(bLoaded && !bRequestPending && (bOccupied || Row.Action == EAction::Save)
					&& (Row.Action != EAction::Apply || !bHandsRestrained));
			}
		}
	}
}

void UMyBondageLifeBodyPresetMenu::RefreshHandsRestriction()
{
	if (!MenuWidget || !AreHandsRestrained)
	{
		return;
	}
	const bool bRestrained = AreHandsRestrained();
	if (bHandsRestrained != bRestrained)
	{
		bHandsRestrained = bRestrained;
		RefreshRows(SlotListError);
	}
}

void UMyBondageLifeBodyPresetMenu::OpenAction(int32 Slot, EAction Action)
{
	if (!MenuWidget || Dialog || bRequestPending || !Names.IsValidIndex(Slot)
		|| (Action != EAction::Save && Names[Slot].IsEmpty())
		|| (Action == EAction::Apply && AreHandsRestrained && AreHandsRestrained()))
	{
		return;
	}

	const bool bSave = Action == EAction::Save;
	Dialog = CreatePopup(MenuWidget->GetOwningPlayer(), bSave
		? TEXT("/Game/UI/WBP_SaveBodyMenu_Confirm.WBP_SaveBodyMenu_Confirm_C")
		: TEXT("/Game/UI/WBP_ConfirmDialog.WBP_ConfirmDialog_C"));
	if (!Dialog)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Body presets: confirmation widget could not be loaded."));
		return;
	}

	UButton* Confirm = Find<UButton>(Dialog, bSave ? TEXT("W_Confirm_Confirm") : TEXT("Confirm"));
	UButton* Cancel = Find<UButton>(Dialog, bSave ? TEXT("W_Confirm_Cancel") : TEXT("Cancel"));
	NameInput = bSave ? Find<UEditableTextBox>(Dialog, TEXT("W_Input_Box")) : nullptr;
	UTextBlock* Prompt = bSave ? nullptr : Find<UTextBlock>(Dialog, TEXT("TextInfo"));
	if (!Confirm || !Cancel || (bSave ? !NameInput : !Prompt))
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Body presets: missing controls in the confirmation widget."));
		CloseDialog();
		return;
	}

	ActiveSlot = Slot;
	ActiveAction = Action;
	if (NameInput)
	{
		NameInput->SetText(FText::FromString(Names[Slot]));
		if (AreHandsRestrained)
		{
			if (UTextBlock* Title = Find<UTextBlock>(Dialog, TEXT("W_Confirm_Title")))
			{
				Title->SetText(FText::FromString(TEXT("保存衣物配置")));
			}
			NameInput->SetHintText(FText::FromString(TEXT("例如：日常搭配1")));
		}
	}
	else
	{
		ConfirmationText = FText::FromString(AreHandsRestrained
			? (Action == EAction::Apply ? TEXT("\u786E\u8BA4\u8981\u8BFB\u53D6\u8FD9\u5957\u8863\u7269\u914D\u7F6E\u5417\uFF1F") : TEXT("\u786E\u8BA4\u8981\u5220\u9664\u8FD9\u5957\u8863\u7269\u914D\u7F6E\u5417\uFF1F"))
			: Action == EAction::Apply ? TEXT("确认要读取这套身体数据吗？") : TEXT("确认要删除这套身体数据吗"));
		Prompt->SetText(ConfirmationText);
	}
	Confirm->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeBodyPresetMenu::ConfirmAction);
	Cancel->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeBodyPresetMenu::CancelAction);
	MenuWidget->SetIsEnabled(false);
	Dialog->AddToViewport(300);
	if (NameInput)
	{
		NameInput->SetUserFocus(Dialog->GetOwningPlayer());
	}
}

void UMyBondageLifeBodyPresetMenu::ConfirmAction()
{
	if (!Dialog || bRequestPending || !Account.IsValid())
	{
		return;
	}

	const FString Name = NameInput ? NameInput->GetText().ToString() : FString();
	const int32 Slot = ActiveSlot;
	const EAction Action = ActiveAction;
	if (Action == EAction::Apply && AreHandsRestrained && AreHandsRestrained())
	{
		CloseDialog();
		RefreshHandsRestriction();
		return;
	}
	Dialog->SetIsEnabled(false);
	bRequestPending = true;
	Account->ChangePreset(static_cast<bool>(AreHandsRestrained), Action, Slot, Name,
		[WeakThis = TWeakObjectPtr<UMyBondageLifeBodyPresetMenu>(this), Slot, Action](
			const FString& SavedName, const FText& Error)
		{
			UMyBondageLifeBodyPresetMenu* Self = WeakThis.Get();
			if (!Self || !Self->MenuWidget)
			{
				return;
			}
			Self->bRequestPending = false;

			if (!Error.IsEmpty())
			{
				if (Self->Dialog)
				{
					Self->Dialog->SetIsEnabled(true);
					if (Self->NameInput)
					{
						Self->NameInput->SetError(Error);
						Self->NameInput->SetUserFocus(Self->Dialog->GetOwningPlayer());
					}
					else if (UTextBlock* Prompt = Find<UTextBlock>(Self->Dialog, TEXT("TextInfo")))
					{
						Prompt->SetText(FText::Format(FText::FromString(TEXT("{0}\n{1}")), Self->ConfirmationText, Error));
					}
				}
				Self->RefreshRows();
				return;
			}

			if (Action == EAction::Apply)
			{
				Self->Close();
				return;
			}

			Self->Names[Slot] = SavedName;
			Self->CloseDialog();
			Self->RefreshRows();
		});
}

void UMyBondageLifeBodyPresetMenu::CancelAction()
{
	CloseDialog();
}

void UMyBondageLifeBodyPresetMenu::CloseMenu()
{
	Close();
}

bool UMyBondageLifeBodyPresetMenu::CloseTopPopup()
{
	if (Dialog)
	{
		CloseDialog();
		if (MenuWidget)
		{
			RefreshRows();
		}
		return true;
	}
	if (MenuWidget)
	{
		Close();
		return true;
	}
	return false;
}

void UMyBondageLifeBodyPresetMenu::CloseDialog()
{
	if (Dialog)
	{
		Dialog->RemoveFromParent();
		Dialog = nullptr;
	}
	NameInput = nullptr;
	ActiveSlot = INDEX_NONE;
	if (MenuWidget)
	{
		MenuWidget->SetIsEnabled(true);
	}
}

void UMyBondageLifeBodyPresetMenu::Close()
{
	CloseDialog();
	if (MenuWidget)
	{
		if (APlayerController* Player = MenuWidget->GetOwningPlayer())
		{
			Player->GetWorldTimerManager().ClearTimer(HandsRestrictionTimer);
		}
		MenuWidget->RemoveFromParent();
		MenuWidget = nullptr;
	}
	if (OnClosed)
	{
		TFunction<void()> Callback = MoveTemp(OnClosed);
		Callback();
	}
}
