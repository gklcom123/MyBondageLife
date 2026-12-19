// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeRestraintPickerWidget.h"

#include "UI/MyBondageLifeUIStyle.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "UI/MyBondageLifeRestraintItemWidget.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Core/MyBondageLifeRestraintCatalog.h"
#include "Engine/Texture2D.h"
#include "MyBondageLife.h"
#include "EngineUtils.h"
#include "MyBondageLifePlayerController.h"
#include "MyBondageLifeCharacter.h"
#include "GameFramework/PlayerState.h"
#include "Core/MyBondageLifeRestraintCatalog.h"


namespace { static void ApplyPickerUIFont(UTextBlock* Label, int32 Size) { if (!Label) { return; } FSlateFontInfo Font = Label->GetFont(); Font.Size = Size; Font.FontObject = MyBondageLifeUI::LoadUIFont(); Label->SetFont(Font); } }


namespace
{
	/** Finds the first UButton inside a named widget (the designer may wrap it). */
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

	UButton* FindNamedButton(UWidgetTree* Tree, const TCHAR* Name)
	{
		return Tree ? FindButtonIn(Tree->FindWidget(Name)) : nullptr;
	}
}
void UMyBondageLifePickerItemProxy::HandleClicked()
{
	if (Owner)
	{
		Owner->HandleItemClicked(ItemId);
	}
}

TSharedRef<SWidget> UMyBondageLifeRestraintPickerWidget::RebuildWidget()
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

void UMyBondageLifeRestraintPickerWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr)
	{
		Account->OnRestraintsChanged.AddUniqueDynamic(this, &UMyBondageLifeRestraintPickerWidget::HandleRestraintsChanged);
		Account->OnShopChanged.AddUniqueDynamic(this, &UMyBondageLifeRestraintPickerWidget::HandleRestraintsChanged);
	}
}

void UMyBondageLifeRestraintPickerWidget::BuildLayout()
{
	// Adopt the designed widgets when the blueprint provides them.
	PickerTitle = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Picker_Title")));
	PickerGrid = Cast<UCanvasPanel>(WidgetTree->FindWidget(TEXT("W_Picker_Grid")));
	PickerUGrid = Cast<UUniformGridPanel>(WidgetTree->FindWidget(TEXT("W_Picker_UGrid")));
	LockActionButton = FindNamedButton(WidgetTree, TEXT("W_Picker_LockAction"));

	RemoveButton = FindNamedButton(WidgetTree, TEXT("W_Picker_Remove"));
	if (!RemoveButton)
	{
		RemoveButton = FindNamedButton(WidgetTree, TEXT("W_Picker_Unequip"));
	}
	LockActionLabel = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Picker_LockAction_Label")));
	CancelButton = FindNamedButton(WidgetTree, TEXT("W_Picker_Cancel"));
	if (!CancelButton)
	{
		CancelButton = FindNamedButton(WidgetTree, TEXT("W_Picker_CancelButton"));
	}
	if (!CancelButton)
	{
		CancelButton = FindNamedButton(WidgetTree, TEXT("W_Picker_Close"));
	}

	if (!PickerTitle || !PickerGrid)
	{
		// Fallback layout so the widget still works before it is designed.
		UVerticalBox* Column = Cast<UVerticalBox>(WidgetTree->RootWidget);
		if (!Column)
		{
			Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PickerRoot"));
			if (WidgetTree->RootWidget)
			{
				// Keep the asset's root: adding to it avoids orphaning authored widgets.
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

		if (!PickerTitle)
		{
			PickerTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("W_Picker_Title"));
			Column->AddChildToVerticalBox(PickerTitle);
		}

		if (!PickerGrid)
		{
			PickerGrid = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("W_Picker_Grid"));
			if (UVerticalBoxSlot* GridSlot = Column->AddChildToVerticalBox(PickerGrid))
			{
				GridSlot->SetHorizontalAlignment(HAlign_Center);
			}
		}

		if (!LockActionButton)
		{
			LockActionButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("W_Picker_LockAction"));
			Column->AddChildToVerticalBox(LockActionButton);

			LockActionLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("W_Picker_LockAction_Label"));
			LockActionLabel->SetJustification(ETextJustify::Center);
			LockActionButton->AddChild(LockActionLabel);
		}

		if (!CancelButton)
		{
			CancelButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("W_Picker_Cancel"));
			Column->AddChildToVerticalBox(CancelButton);

			UTextBlock* CancelLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			CancelLabel->SetText(FText::FromString(TEXT("\u53D6\u6D88")));
			CancelLabel->SetJustification(ETextJustify::Center);
			CancelButton->AddChild(CancelLabel);

			ApplyPickerUIFont(PickerTitle, 24);
			ApplyPickerUIFont(LockActionLabel, 20);
			ApplyPickerUIFont(CancelLabel, 20);
		}
	}

	// Bind only real instances, never during design time: a missing widget used to
	// crash the delegate access detector.
	if (!IsDesignTime())
	{
		if (IsValid(LockActionButton))
		{
			LockActionButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRestraintPickerWidget::HandleLockActionClicked);
		}
		if (IsValid(CancelButton))
		{
			CancelButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRestraintPickerWidget::HandleCancelClicked);
		}
		if (IsValid(RemoveButton))
		{
			RemoveButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRestraintPickerWidget::HandleRemoveClicked);
		}
	}

	UE_LOG(LogMyBondageLife, Log,
		TEXT("Picker: adopted title=%d grid=%d lockAction=%d cancel=%d"),
		PickerTitle ? 1 : 0, PickerGrid ? 1 : 0, LockActionButton ? 1 : 0, CancelButton ? 1 : 0);

	if (IsValid(RemoveButton))
	{
		RemoveButton->SetVisibility(ESlateVisibility::Collapsed);
	}

	SetVisibility(ESlateVisibility::Collapsed);
	OnLayoutBuilt();
}

void UMyBondageLifeRestraintPickerWidget::OpenForSlot(int32 SlotIndex, const FString& InViewAccount)
{
	PickerSlot = SlotIndex;
	ViewAccount = InViewAccount;

	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Slot))
	{
		CanvasSlot->SetZOrder(150);
	}

	RefreshContents();
	SetVisibility(ESlateVisibility::Visible);
}

void UMyBondageLifeRestraintPickerWidget::ClosePicker()
{
	SetVisibility(ESlateVisibility::Collapsed);
	OnPickerClosed.Broadcast(PickerSlot);
}

void UMyBondageLifeRestraintPickerWidget::RefreshContents()
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	if (!PickerGrid && !PickerUGrid)
	{
		// Nothing to fill, but the 脱下 / 上锁 state still has to be right.
		const FString WornOnly = ViewAccount.IsEmpty()
			? Account->GetEquippedRestraint(PickerSlot)
			: Account->GetViewedRestraint(PickerSlot);
		if (IsValid(RemoveButton))
		{
			RemoveButton->SetVisibility(WornOnly.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		}
		return;
	}

	const bool bOther = !ViewAccount.IsEmpty();
	const FString WornId = bOther
		? Account->GetViewedRestraint(PickerSlot)
		: Account->GetEquippedRestraint(PickerSlot);
	const FMyBondageLifeRestraintLock Lock = bOther
		? Account->GetViewedLock(PickerSlot)
		: Account->GetRestraintLock(PickerSlot);

	if (PickerGrid) { PickerGrid->ClearChildren(); }
	if (PickerUGrid) { PickerUGrid->ClearChildren(); }
	ItemProxies.Reset();
	ItemWidgets.Reset();


	if (Lock.LockType == 0)
	{
		auto Items = FMyBondageLifeRestraintCatalog::GetItemsForSlot(PickerSlot);
		// Preserve data table order within each ownership group.
		Items.StableSort([Account](const FMyBondageLifeRestraintItem& A, const FMyBondageLifeRestraintItem& B)
		{
			return Account->OwnsRestraint(A.ItemId) && !Account->OwnsRestraint(B.ItemId);
		});
		int32 Index = 0;
		for (const FMyBondageLifeRestraintItem* Item : Items)
		{
			// CantVisiable：不在选择列表里显示（仍可被穿戴/脱下）。
			if (Item->bCantVisiable)
			{
				continue;
			}
			const bool bOwnedForGrid = Account->OwnsRestraint(Item->ItemId);
			if (Item->bShowInOwn && !bOwnedForGrid)
			{
				continue;
			}
			if (PickerUGrid)
			{
				UClass* ItemClass = LoadClass<UMyBondageLifeRestraintItemWidget>(nullptr,
					TEXT("/Game/UI/WBP_RestraintItem.WBP_RestraintItem_C"));
				if (!ItemClass)
				{
					ItemClass = UMyBondageLifeRestraintItemWidget::StaticClass();
				}
				UMyBondageLifeRestraintItemWidget* ItemWidget = CreateWidget<UMyBondageLifeRestraintItemWidget>(this, ItemClass);
				if (ItemWidget)
				{
					ItemWidget->SetupItem(Item->ItemId, FMyBondageLifeRestraintCatalog::GetDisplayName(Item->ItemId), bOwnedForGrid, Item->Icon.LoadSynchronous());
					ItemWidget->OnPicked.AddUniqueDynamic(this, &UMyBondageLifeRestraintPickerWidget::HandleItemPicked);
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

			const int32 Col = Index % 4;
			const int32 Row = Index / 4;
			++Index;

			USizeBox* CellSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			CellSize->SetWidthOverride(150.0f);
			CellSize->SetHeightOverride(215.0f);
			if (UCanvasPanelSlot* CellSlot = PickerGrid->AddChildToCanvas(CellSize))
			{
				CellSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
				CellSlot->SetAlignment(FVector2D(0.0f, 0.0f));
				CellSlot->SetPosition(FVector2D(Col * 170.0f, Row * 225.0f));
				CellSlot->SetAutoSize(true);
			}

			UButton* ItemButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
			CellSize->AddChild(ItemButton);

		// 商店：付费且未购买的道具置灰。
		bool bOwned = true;
		if (const UMyBondageLifeAccountSubsystem* ShopAccount = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
		{
			bOwned = ShopAccount->OwnsRestraint(Item->ItemId);
		}
		ItemButton->SetIsEnabled(bOwned);

			UMyBondageLifePickerItemProxy* Proxy = NewObject<UMyBondageLifePickerItemProxy>(this);
			Proxy->Owner = this;
			Proxy->ItemId = Item->ItemId;
			Proxy->Slot = PickerSlot;
			ItemProxies.Add(Proxy);
			ItemButton->OnClicked.AddUniqueDynamic(Proxy, &UMyBondageLifePickerItemProxy::HandleClicked);

			UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			ItemButton->AddChild(Column);

			USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			IconSize->SetWidthOverride(150.0f);
			IconSize->SetHeightOverride(150.0f);
			if (UVerticalBoxSlot* IconSlot = Column->AddChildToVerticalBox(IconSize))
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
			FString LabelText = FMyBondageLifeRestraintCatalog::GetDisplayName(Item->ItemId);
			FLinearColor LabelColor = FLinearColor(0.05f, 0.05f, 0.05f, 1.0f);
		if (!bOwned)
		{
			LabelText += TEXT("（未购买）");
			LabelColor = FLinearColor(0.85f, 0.10f, 0.10f, 1.0f);
		}
		NameLabel->SetText(FText::FromString(LabelText));
		NameLabel->SetColorAndOpacity(FSlateColor(LabelColor));

	// 统一字体 + 自动换行 + 略小字号，长名称不会溢出格子。
	NameLabel->SetAutoWrapText(true);
	NameLabel->SetWrapTextAt(140.0f);
	{
		FSlateFontInfo NameFont = NameLabel->GetFont();
		NameFont.Size = 16;
		NameFont.FontObject = MyBondageLifeUI::LoadUIFont();
		NameLabel->SetFont(NameFont);
	}

			NameLabel->SetJustification(ETextJustify::Center);
			if (UVerticalBoxSlot* NameSlot = Column->AddChildToVerticalBox(NameLabel))
			{
				NameSlot->SetHorizontalAlignment(HAlign_Center);
			}
		}
	}

	// 脱下 only makes sense when the slot holds something and is not locked.
	if (IsValid(RemoveButton))
	{
		RemoveButton->SetVisibility((!WornId.IsEmpty() && Lock.LockType == 0)
			? ESlateVisibility::Visible
			: ESlateVisibility::Collapsed);
	}

	// Lock action: 上锁 when free, 开锁 when locked and allowed.
	if (LockActionButton && LockActionLabel)
	{
		if (Lock.LockType > 0)
		{
			LockActionLabel->SetText(FText::FromString(TEXT("\u5F00\u9501")));
			LockActionButton->SetIsEnabled(Lock.bCanUnlock);
		}
		else
		{
			LockActionLabel->SetText(FText::FromString(TEXT("\u4E0A\u9501")));
			LockActionButton->SetIsEnabled(!WornId.IsEmpty());
		}
	}
}

void UMyBondageLifeRestraintPickerWidget::HandleItemClicked(FName ItemId)
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	const bool bOther = !ViewAccount.IsEmpty();
	const FString WornId = bOther
		? Account->GetViewedRestraint(PickerSlot)
		: Account->GetEquippedRestraint(PickerSlot);

	// 有 WearTime 的拘束：走进度流程，而不是瞬间穿戴。
	if (WornId != ItemId.ToString())
	{
		if (AMyBondageLifePlayerController* CheckPC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
		{
			if (!CheckPC->CanEquipRestraintFor(ViewAccount, ItemId))
			{
				return;
			}
		}
		const FMyBondageLifeRestraintItem* PickedItem = FMyBondageLifeRestraintCatalog::Find(ItemId);
		const float WearTime = PickedItem ? PickedItem->WearTime : 0.0f;
		UE_LOG(LogMyBondageLife, Log, TEXT("Bondage: picker item=%s wearTime=%.2f other=%d"),
			*ItemId.ToString(), WearTime, bOther ? 1 : 0);

		if (WearTime > 0.0f)
		{
			if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
			{
				AMyBondageLifeCharacter* Binder = Cast<AMyBondageLifeCharacter>(PC->GetPawn());
				AMyBondageLifeCharacter* Target = Binder;
				bool bSelfTarget = true;

				if (bOther && Binder)
				{
					for (TActorIterator<AMyBondageLifeCharacter> It(GetWorld()); It; ++It)
					{
						AMyBondageLifeCharacter* Candidate = *It;
						if (!Candidate || Candidate == Binder)
						{
							continue;
						}

						// 账号名（可能为空）或 PlayerState 名字（登录时 SetName 为账号）都参与匹配。
						const FString CandidateAccount = Candidate->GetAccountName();
						const FString CandidateStateName = Candidate->GetPlayerState()
							? Candidate->GetPlayerState()->GetPlayerName() : FString();

						if (CandidateAccount.Equals(ViewAccount, ESearchCase::IgnoreCase)
							|| CandidateStateName.Equals(ViewAccount, ESearchCase::IgnoreCase))
						{
							Target = Candidate;
							bSelfTarget = false;
							break;
						}
					}
				}

				if (Binder && Target && (!bOther || !bSelfTarget))
				{
					UE_LOG(LogMyBondageLife, Log, TEXT("Bondage: start binder=%s target=%s self=%d"),
						*Binder->GetName(), *Target->GetName(), bSelfTarget ? 1 : 0);

					PC->StartBondageWear(PickerSlot, ItemId, Target, WearTime, bSelfTarget, bOther ? ViewAccount : FString());
					PC->CloseWardrobeForBondage();
					ClosePicker();
					return;
				}

				// 好友不在房间 / 找不到角色：退回原来的瞬间穿戴（并打印房间内所有账号便于排查）。
				{
					FString Names;
					for (TActorIterator<AMyBondageLifeCharacter> It(GetWorld()); It; ++It)
					{
						if (AMyBondageLifeCharacter* RoomChar = *It)
						{
							const FString StateName = RoomChar->GetPlayerState() ? RoomChar->GetPlayerState()->GetPlayerName() : FString();
							Names += FString::Printf(TEXT("[acct=%s state=%s] "), *RoomChar->GetAccountName(), *StateName);
						}
					}

					UE_LOG(LogMyBondageLife, Warning,
						TEXT("Bondage: target %s not found in room. candidates: %s"), *ViewAccount, *Names);
				}
			}
		}
	}

	if (WornId == ItemId.ToString())
	{
		if (bOther)
		{
			if (AMyBondageLifePlayerController* LockPC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
			{
				if (!LockPC->CanRemoveRestraintFromSlot(ViewAccount, PickerSlot))
				{
					return;
				}
			}
			Account->UnequipRestraintFor(ViewAccount, PickerSlot);
		}
		else
		{
			if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
			{
				if (PC->TryStartStruggleFromSlot(PickerSlot))
				{
					ClosePicker();
					return;
				}
			}
			if (AMyBondageLifePlayerController* LockPC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
			{
				if (!LockPC->CanRemoveRestraintFromSlot(ViewAccount, PickerSlot))
				{
					return;
				}
			}
			Account->UnequipRestraint(PickerSlot);
		}
	}
	else if (bOther)
	{
		Account->EquipRestraintFor(ViewAccount, PickerSlot, ItemId.ToString());
	}
	else
	{
		Account->EquipRestraint(PickerSlot, ItemId.ToString());
	}

	ClosePicker();
}

void UMyBondageLifeRestraintPickerWidget::HandleCancelClicked()
{
	ClosePicker();
}

void UMyBondageLifeRestraintPickerWidget::HandleLockActionClicked()
{
	// The wardrobe owns the lock menus: it reacts to this request.
	OnLockRequested.Broadcast(PickerSlot);
}

void UMyBondageLifeRestraintPickerWidget::HandleRestraintsChanged()
{
	if (PickerSlot != INDEX_NONE && GetVisibility() == ESlateVisibility::Visible)
	{
		RefreshContents();
	}
}

void UMyBondageLifeRestraintPickerWidget::HandleRemoveClicked()
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	if (ViewAccount.IsEmpty())
	{
			if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
			{
				if (PC->TryStartStruggleFromSlot(PickerSlot))
				{
					ClosePicker();
					return;
				}
			}
			if (AMyBondageLifePlayerController* LockPC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
			{
				if (!LockPC->CanRemoveRestraintFromSlot(ViewAccount, PickerSlot))
				{
					return;
				}
			}
		Account->UnequipRestraint(PickerSlot);
	}
	else
	{
			if (AMyBondageLifePlayerController* LockPC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
			{
				if (!LockPC->CanRemoveRestraintFromSlot(ViewAccount, PickerSlot))
				{
					return;
				}
			}
		Account->UnequipRestraintFor(ViewAccount, PickerSlot);
	}

	ClosePicker();
}



void UMyBondageLifeRestraintPickerWidget::HandleItemPicked(FName ItemId)
{
	HandleItemClicked(ItemId);
}
