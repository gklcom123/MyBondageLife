// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeRemoteWidgets.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Core/MyBondageLifeRestraintCatalog.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "MyBondageLife.h"
#include "MyBondageLifeCharacter.h"
#include "MyBondageLifePlayerController.h"

namespace
{
	const TCHAR* GearGlyph(int32 InGear)
	{
		switch (FMath::Clamp(InGear, 1, 3))
		{
		case 2: return TEXT("\u2461");
		case 3: return TEXT("\u2462");
		default: return TEXT("\u2460");
		}
	}

	const TCHAR* AllowGroupLabel(int32 Group)
	{
		switch (FMath::Clamp(Group, 1, 4))
		{
		case 2: return TEXT("\u4E3B\u4EBA\u3001\u604B\u4EBA");
		case 3: return TEXT("\u4E3B\u4EBA\u3001\u604B\u4EBA\u3001\u670B\u53CB");
		case 4: return TEXT("\u6240\u6709\u4EBA");
		default: return TEXT("\u4E3B\u4EBA");
		}
	}

	FString AllowGroupTip(int32 Group)
	{
		return FString::Printf(TEXT("\u5F53\u524D\u5141\u8BB8\u7684\u4EBA\u4E3A\uFF1A%s"), AllowGroupLabel(Group));
	}

	void ApplySwitchButtonStyle(UButton* Button, UTexture2D* OnTexture, UTexture2D* OffTexture, bool bIsOn)
	{
		if (!Button)
		{
			return;
		}
		UTexture2D* Texture = bIsOn ? OnTexture : OffTexture;
		if (!Texture)
		{
			return;
		}

		FSlateBrush ImageBrush;
		ImageBrush.SetResourceObject(Texture);
		ImageBrush.DrawAs = ESlateBrushDrawType::Image;
		ImageBrush.Tiling = ESlateBrushTileType::NoTile;
		ImageBrush.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());

		FButtonStyle Style = Button->GetStyle();
		Style.SetNormal(ImageBrush);
		Style.SetHovered(ImageBrush);
		Style.SetPressed(ImageBrush);
		FSlateBrush DisabledBrush = ImageBrush;
		DisabledBrush.TintColor = FSlateColor(FLinearColor(0.35f, 0.35f, 0.35f, 1.0f));
		Style.SetDisabled(DisabledBrush);
		Button->SetStyle(Style);
	}

	/** Is Ancestor the same widget as Widget or one of its parents? */
	bool IsWidgetSelfOrAncestor(const UWidget* Ancestor, const UWidget* Widget)
	{
		if (!Ancestor || !Widget)
		{
			return false;
		}
		for (const UWidget* Current = Widget; Current; Current = Current->GetParent())
		{
			if (Current == Ancestor)
			{
				return true;
			}
		}
		return false;
	}
}

// ---------------------------------------------------------------------------
// Row
// ---------------------------------------------------------------------------

TSharedRef<SWidget> UMyBondageLifeRemoteRowWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"));
	}

	if (!IsDesignTime() && WidgetTree && !bLayoutBuilt)
	{
		bLayoutBuilt = true;

		IconImage = Cast<UImage>(WidgetTree->FindWidget(TEXT("W_Image")));
		NameText = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Name")));
		OwnerText = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Owner")));
		StatusText = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_Status")));
		TipText = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("W_TipText")));
		UpButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_UpGear")));
		DownButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_DownGear")));
		AllowSwitchButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Allow_Switch")));
		SwitchButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Switch")));
		SelectButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Select")));
		EleButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Ele")));
		EleButtonContainer = EleButton ? EleButton->GetParent() : nullptr;
		SwitchOnTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/2DAssest/UI/UI_Switch_Close.UI_Switch_Close"));
		SwitchOffTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/2DAssest/UI/UI_Switch_Open.UI_Switch_Open"));

		if (UpButton)
		{
			UpButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRemoteRowWidget::HandleUpClicked);
		}
		if (DownButton)
		{
			DownButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRemoteRowWidget::HandleDownClicked);
		}
		if (AllowSwitchButton)
		{
			AllowSwitchButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRemoteRowWidget::HandleAllowSwitchClicked);
		}
		if (SwitchButton)
		{
			SwitchButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRemoteRowWidget::HandleSwitchClicked);
		}
		if (EleButton)
		{
			EleButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRemoteRowWidget::HandleShockClicked);
		}

		if (!UpButton || !DownButton || !AllowSwitchButton || !SwitchButton || !EleButton)
		{
			UE_LOG(LogMyBondageLife, Warning,
				TEXT("RemoteRow: missing buttons (up=%d down=%d allow=%d switch=%d ele=%d)."),
				UpButton != nullptr, DownButton != nullptr, AllowSwitchButton != nullptr, SwitchButton != nullptr,
				EleButton != nullptr);
		}

		ApplyVisualState();
	}

	return Super::RebuildWidget();
}

void UMyBondageLifeRemoteRowWidget::Configure(
	const FMyBondageLifeRemoteRestraintEntry& InEntry,
	const FMyBondageLifeRestraintItem& InItem,
	const FString& InOwnerAccount,
	const FString& InTargetDisplayName,
	bool bInOwnRow,
	bool bInHandsBlocked)
{
	const int32 NewMaxGear = InItem.GetEffectiveMaxGear();
	const int32 NewGear = FMath::Clamp(InEntry.Gear, 1, NewMaxGear);
	const int32 NewAllowGroup = FMath::Clamp(InEntry.AllowGroup, 1, 4);
	const int32 NewAllowGroupMin = FMath::Clamp(InEntry.AllowGroupMin, 1, 4);
	const int32 NewAllowGroupMax = FMath::Clamp(InEntry.AllowGroupMax, NewAllowGroupMin, 4);
	const bool bNewCanControlGear = bInOwnRow || InEntry.bCanControlGear;
	const bool bNewCanChangeAllowGroup = bInOwnRow || InEntry.bCanChangeAllowGroup;
	const bool bNewIsElectricToy = InItem.IsElectricToy();
	if (bConfigured
		&& Slot == InEntry.Slot
		&& ItemId == InEntry.ItemId
		&& Gear == NewGear
		&& MaxGear == NewMaxGear
		&& AllowGroup == NewAllowGroup
		&& AllowGroupMin == NewAllowGroupMin
		&& AllowGroupMax == NewAllowGroupMax
		&& bOwnRow == bInOwnRow
		&& bCanControlGear == bNewCanControlGear
		&& bCanChangeAllowGroup == bNewCanChangeAllowGroup
		&& bIsOn == InEntry.bIsOn
		&& bIsElectricToy == bNewIsElectricToy
		&& bHandsBlocked == bInHandsBlocked
		&& OwnerAccount == InOwnerAccount
		&& TargetDisplayName == InTargetDisplayName)
	{
		return;
	}

	Slot = InEntry.Slot;
	ItemId = InEntry.ItemId;
	Gear = NewGear;
	MaxGear = NewMaxGear;
	AllowGroup = NewAllowGroup;
	AllowGroupMin = NewAllowGroupMin;
	AllowGroupMax = NewAllowGroupMax;
	bOwnRow = bInOwnRow;
	bCanControlGear = bNewCanControlGear;
	bCanChangeAllowGroup = bNewCanChangeAllowGroup;
	bIsOn = InEntry.bIsOn;
	bIsElectricToy = bNewIsElectricToy;
	bHandsBlocked = bInHandsBlocked;
	OwnerAccount = InOwnerAccount;
	TargetDisplayName = InTargetDisplayName;

	if (NameText)
	{
		NameText->SetText(FText::FromString(InItem.Name));
	}
	if (OwnerText)
	{
		OwnerText->SetText(FText::FromString(TargetDisplayName));
	}
	if (IconImage)
	{
		if (UTexture2D* Icon = InItem.Icon.LoadSynchronous())
		{
			IconImage->SetBrushFromTexture(Icon, true);
		}
	}
	bConfigured = true;
	ApplyVisualState();
}

void UMyBondageLifeRemoteRowWidget::ApplyVisualState()
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(GearGlyph(Gear)));
	}
	if (TipText)
	{
		TipText->SetText(FText::FromString(AllowGroupTip(AllowGroup)));
	}
	if (OwnerText)
	{
		OwnerText->SetText(FText::FromString(TargetDisplayName));
	}
	if (UpButton)
	{
		UpButton->SetIsEnabled(!bHandsBlocked && bCanControlGear && bIsOn && Gear < MaxGear);
	}
	if (DownButton)
	{
		DownButton->SetIsEnabled(!bHandsBlocked && bCanControlGear && bIsOn && Gear > 1);
	}
	if (AllowSwitchButton)
	{
		AllowSwitchButton->SetIsEnabled(!bHandsBlocked && bCanChangeAllowGroup && bIsOn);
	}
	if (SwitchButton)
	{
		SwitchButton->SetIsEnabled(!bHandsBlocked && bCanControlGear);
		ApplySwitchButtonStyle(SwitchButton, SwitchOnTexture, SwitchOffTexture, bIsOn);
	}
	if (EleButton)
	{
		EleButton->SetVisibility(bIsElectricToy ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		// W_Ele is independent of the power state; it can always fire while the toy is off.
		EleButton->SetIsEnabled(!bHandsBlocked && bCanControlGear);
	}
	if (EleButtonContainer)
	{
		EleButtonContainer->SetVisibility(bIsElectricToy ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (SelectButton)
	{
		SelectButton->SetIsEnabled(!bHandsBlocked);
	}
}

void UMyBondageLifeRemoteRowWidget::HandleUpClicked()
{
	if (bHandsBlocked || !bCanControlGear || !bIsOn || Gear >= MaxGear)
	{
		return;
	}
	OnGearRequested.Broadcast(OwnerAccount, Slot, Gear + 1, TargetDisplayName);
}

void UMyBondageLifeRemoteRowWidget::HandleDownClicked()
{
	if (bHandsBlocked || !bCanControlGear || !bIsOn || Gear <= 1)
	{
		return;
	}
	OnGearRequested.Broadcast(OwnerAccount, Slot, Gear - 1, TargetDisplayName);
}

void UMyBondageLifeRemoteRowWidget::HandleAllowSwitchClicked()
{
	if (bHandsBlocked || !bCanChangeAllowGroup || !bIsOn)
	{
		return;
	}

	// Allowed states are AllowGroupMin..AllowGroupMax. If the current state is below
	// this viewer's range (e.g. a friend viewing an A row), jump to the min valid state.
	int32 NextGroup = AllowGroup;
	if (AllowGroup < AllowGroupMin)
	{
		NextGroup = AllowGroupMin;
	}
	else
	{
		NextGroup = AllowGroup + 1;
		if (NextGroup > AllowGroupMax)
		{
			NextGroup = AllowGroupMin;
		}
	}
	if (NextGroup == AllowGroup || NextGroup < 1 || NextGroup > 4)
	{
		return;
	}
	OnAllowGroupRequested.Broadcast(OwnerAccount, Slot, NextGroup);
}

void UMyBondageLifeRemoteRowWidget::HandleSwitchClicked()
{
	if (bHandsBlocked || !bCanControlGear)
	{
		return;
	}
	OnPowerRequested.Broadcast(OwnerAccount, Slot, !bIsOn, TargetDisplayName);
}

void UMyBondageLifeRemoteRowWidget::HandleShockClicked()
{
	if (!bIsElectricToy || bHandsBlocked || !bCanControlGear)
	{
		return;
	}
	// W_Ele fires regardless of bIsOn.
	OnShockRequested.Broadcast(OwnerAccount, Slot, ItemId, TargetDisplayName);
}

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------

TSharedRef<SWidget> UMyBondageLifeRemoteWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"));
	}

	if (!IsDesignTime() && WidgetTree && !bLayoutBuilt)
	{
		bLayoutBuilt = true;

		OwnButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Switch_Btn_Own")));
		OtherButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Switch_Btn_Other")));
		CloseButton = Cast<UButton>(WidgetTree->FindWidget(TEXT("W_Close")));
		if (OwnButton)
		{
			OwnButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRemoteWidget::HandleOwnClicked);
		}
		if (OtherButton)
		{
			OtherButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRemoteWidget::HandleOtherClicked);
		}
		if (CloseButton)
		{
			CloseButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRemoteWidget::HandleCloseClicked);
		}

		ListBox = Cast<UPanelWidget>(WidgetTree->FindWidget(TEXT("W_List")));
		if (!ListBox)
		{
			TArray<UWidget*> AllWidgets;
			WidgetTree->GetAllWidgets(AllWidgets);
			for (UWidget* Candidate : AllWidgets)
			{
				if (UScrollBox* Scroll = Cast<UScrollBox>(Candidate))
				{
					ListBox = Scroll;
					break;
				}
			}
		}

		UWidget* PrimaryHint = WidgetTree->FindWidget(TEXT("W_EmptyHint"));
		UWidget* SecondaryHint = WidgetTree->FindWidget(TEXT("W_EmptyHint_1"));
		if (!PrimaryHint)
		{
			PrimaryHint = SecondaryHint;
			SecondaryHint = nullptr;
		}
		if (PrimaryHint && SecondaryHint && PrimaryHint != SecondaryHint)
		{
			if (IsWidgetSelfOrAncestor(PrimaryHint, SecondaryHint))
			{
				EmptyHint = PrimaryHint;
				EmptyHintInner = SecondaryHint;
			}
			else if (IsWidgetSelfOrAncestor(SecondaryHint, PrimaryHint))
			{
				EmptyHint = SecondaryHint;
				EmptyHintInner = PrimaryHint;
			}
			else
			{
				EmptyHint = PrimaryHint;
				SecondaryHint->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		else
		{
			EmptyHint = PrimaryHint;
		}

		if (!ListBox)
		{
			UE_LOG(LogMyBondageLife, Warning, TEXT("Remote: W_List container not found."));
		}
		if (!OwnButton || !OtherButton || !CloseButton)
		{
			UE_LOG(LogMyBondageLife, Warning,
				TEXT("Remote: missing buttons (own=%d other=%d close=%d)."),
				OwnButton != nullptr, OtherButton != nullptr, CloseButton != nullptr);
		}
		UE_LOG(LogMyBondageLife, Log,
			TEXT("Remote: widgets own=%d other=%d close=%d list=%s empty=%s inner=%s."),
			OwnButton != nullptr, OtherButton != nullptr, CloseButton != nullptr,
			ListBox ? *ListBox->GetClass()->GetName() : TEXT("none"),
			EmptyHint ? *EmptyHint->GetClass()->GetName() : TEXT("none"),
			EmptyHintInner ? *EmptyHintInner->GetClass()->GetName() : TEXT("none"));
		UpdateTabButtons();
	}

	return Super::RebuildWidget();
}

void UMyBondageLifeRemoteWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BindAccountDelegates();
	bHandsBlocked = IsHandsBlocked();
	bRowsDirty = true;
}

void UMyBondageLifeRemoteWidget::NativeDestruct()
{
	UnbindAccountDelegates();
	Super::NativeDestruct();
}

void UMyBondageLifeRemoteWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	const ESlateVisibility PanelVisibility = GetVisibility();
	if (PanelVisibility == ESlateVisibility::Collapsed || PanelVisibility == ESlateVisibility::Hidden)
	{
		return;
	}

	BindAccountDelegates();

	const bool bNowBlocked = IsHandsBlocked();
	if (bNowBlocked != bHandsBlocked)
	{
		bHandsBlocked = bNowBlocked;
		bRowsDirty = true;
	}

	if (bRowsDirty)
	{
		bRowsDirty = false;
		RebuildRows();
	}

	if (!bShowOwn)
	{
		RefreshAccumulator += InDeltaTime;
		if (RefreshAccumulator >= 1.5f)
		{
			RefreshAccumulator = 0.0f;
			RefreshOtherAccounts();
		}
	}
}

void UMyBondageLifeRemoteWidget::OpenPanel()
{
	BindAccountDelegates();
	bShowOwn = true;
	UpdateTabButtons();
	RefreshAccumulator = 0.0f;
	bHandsBlocked = IsHandsBlocked();
	bRowsDirty = false;
	RebuildRows();
}

void UMyBondageLifeRemoteWidget::BindAccountDelegates()
{
	if (bDelegatesBound)
	{
		return;
	}
	UMyBondageLifeAccountSubsystem* Account = GetAccount();
	if (!Account)
	{
		return;
	}
	Account->OnRestraintsChanged.AddUniqueDynamic(this, &UMyBondageLifeRemoteWidget::HandleOwnRestraintsChanged);
	Account->OnRemoteRestraintsChanged.AddUniqueDynamic(this, &UMyBondageLifeRemoteWidget::HandleRemoteRestraintsChanged);
	bDelegatesBound = true;
}

void UMyBondageLifeRemoteWidget::UnbindAccountDelegates()
{
	if (!bDelegatesBound)
	{
		return;
	}
	if (UMyBondageLifeAccountSubsystem* Account = GetAccount())
	{
		Account->OnRestraintsChanged.RemoveDynamic(this, &UMyBondageLifeRemoteWidget::HandleOwnRestraintsChanged);
		Account->OnRemoteRestraintsChanged.RemoveDynamic(this, &UMyBondageLifeRemoteWidget::HandleRemoteRestraintsChanged);
	}
	bDelegatesBound = false;
}

UMyBondageLifeAccountSubsystem* UMyBondageLifeRemoteWidget::GetAccount() const
{
	return GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
}

AMyBondageLifeCharacter* UMyBondageLifeRemoteWidget::GetLocalCharacter() const
{
	return Cast<AMyBondageLifeCharacter>(GetOwningPlayerPawn());
}

bool UMyBondageLifeRemoteWidget::IsHandsBlocked() const
{
	const AMyBondageLifeCharacter* LocalCharacter = GetLocalCharacter();
	return LocalCharacter && LocalCharacter->GetArmActive();
}

void UMyBondageLifeRemoteWidget::HandleOwnClicked()
{
	bShowOwn = true;
	UpdateTabButtons();
	RefreshAccumulator = 0.0f;
	bHandsBlocked = IsHandsBlocked();
	bRowsDirty = false;
	RebuildRows();
}

void UMyBondageLifeRemoteWidget::HandleOtherClicked()
{
	bShowOwn = false;
	UpdateTabButtons();
	RefreshAccumulator = 0.0f;
	bHandsBlocked = IsHandsBlocked();
	RefreshOtherAccounts();
	bRowsDirty = false;
	RebuildRows();
}

void UMyBondageLifeRemoteWidget::UpdateTabButtons()
{
	if (OwnButton)
	{
		OwnButton->SetIsEnabled(!bShowOwn);
	}
	if (OtherButton)
	{
		OtherButton->SetIsEnabled(bShowOwn);
	}
}

void UMyBondageLifeRemoteWidget::HandleCloseClicked()
{
	OnCloseRequested.Broadcast();
}

void UMyBondageLifeRemoteWidget::HandleOwnRestraintsChanged()
{
	if (bShowOwn)
	{
		bRowsDirty = true;
	}
}

void UMyBondageLifeRemoteWidget::HandleRemoteRestraintsChanged(const FString& AccountName)
{
	if (!bShowOwn)
	{
		bRowsDirty = true;
	}
}

void UMyBondageLifeRemoteWidget::HandleRowGearRequested(const FString& OwnerAccount, int32 InSlot, int32 NewGear, const FString& TargetDisplayName)
{
	if (UMyBondageLifeAccountSubsystem* Account = GetAccount())
	{
		Account->SetRestraintGearFor(OwnerAccount, InSlot, NewGear, TargetDisplayName);
	}
}

void UMyBondageLifeRemoteWidget::HandleRowAllowGroupRequested(const FString& OwnerAccount, int32 InSlot, int32 NewAllowGroup)
{
	if (UMyBondageLifeAccountSubsystem* Account = GetAccount())
	{
		Account->SetRestraintAllowGroupFor(OwnerAccount, InSlot, NewAllowGroup);
	}
}

void UMyBondageLifeRemoteWidget::HandleRowPowerRequested(const FString& OwnerAccount, int32 InSlot, bool bNewIsOn, const FString& TargetDisplayName)
{
	if (UMyBondageLifeAccountSubsystem* Account = GetAccount())
	{
		Account->SetRestraintPowerFor(OwnerAccount, InSlot, bNewIsOn, TargetDisplayName);
	}
}

void UMyBondageLifeRemoteWidget::HandleRowShockRequested(const FString& OwnerAccount, int32 InSlot,
	const FString& InItemId, const FString& TargetDisplayName)
{
	if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetOwningPlayer()))
	{
		PC->RequestRestraintElectricShock(OwnerAccount, InItemId, InSlot, TargetDisplayName);
	}
}

void UMyBondageLifeRemoteWidget::RefreshOtherAccounts()
{
	UMyBondageLifeAccountSubsystem* Account = GetAccount();
	if (!Account)
	{
		return;
	}

	TArray<FString> Accounts;
	TMap<FString, FString> Names;
	const AMyBondageLifeCharacter* LocalCharacter = GetLocalCharacter();
	for (TActorIterator<AMyBondageLifeCharacter> It(GetWorld()); It; ++It)
	{
		const AMyBondageLifeCharacter* Character = *It;
		if (!Character || Character == LocalCharacter)
		{
			continue;
		}
		const FString AccountName = Character->GetAccountName();
		if (AccountName.IsEmpty() || AccountName.Equals(Account->GetAccountName(), ESearchCase::IgnoreCase))
		{
			continue;
		}
		FString DisplayName = Character->GetCharacterName().ToString();
		if (DisplayName.IsEmpty())
		{
			DisplayName = AccountName;
		}
		if (!Accounts.Contains(AccountName))
		{
			Accounts.Add(AccountName);
			Names.Add(AccountName, DisplayName);
		}
	}
	Accounts.Sort();

	FString Signature;
	for (const FString& Name : Accounts)
	{
		Signature += Name;
		Signature += TEXT("=");
		Signature += Names.FindRef(Name);
		Signature += TEXT("|");
	}
	if (Signature != OtherRoomSignature)
	{
		OtherRoomSignature = Signature;
		OtherAccounts = Accounts;
		OtherDisplayNames = Names;
		bRowsDirty = true;
	}

	Account->RefreshRemoteRestraintsFor(Accounts);
}

void UMyBondageLifeRemoteWidget::ClearListRows()
{
	if (ListBox)
	{
		const TArray<UWidget*> Children = ListBox->GetAllChildren();
		for (UWidget* Child : Children)
		{
			if (!Child)
			{
				continue;
			}
			if (IsWidgetSelfOrAncestor(Child, EmptyHint) || IsWidgetSelfOrAncestor(Child, EmptyHintInner))
			{
				continue;
			}
			ListBox->RemoveChild(Child);
		}
	}
	Rows.Reset();
}

void UMyBondageLifeRemoteWidget::AddRow(
	const FMyBondageLifeRemoteRestraintEntry& InEntry,
	const FMyBondageLifeRestraintItem& InItem,
	const FString& InOwnerAccount,
	const FString& InTargetDisplayName,
	bool bInOwnRow)
{
	if (!ListBox)
	{
		return;
	}

	UClass* RowClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_RemoteRow.WBP_RemoteRow_C"));
	if (!RowClass || !RowClass->IsChildOf(UMyBondageLifeRemoteRowWidget::StaticClass()))
	{
		RowClass = UMyBondageLifeRemoteRowWidget::StaticClass();
	}

	UMyBondageLifeRemoteRowWidget* Row = CreateWidget<UMyBondageLifeRemoteRowWidget>(this, RowClass);
	if (!Row)
	{
		return;
	}
	Row->OnGearRequested.AddUniqueDynamic(this, &UMyBondageLifeRemoteWidget::HandleRowGearRequested);
	Row->OnAllowGroupRequested.AddUniqueDynamic(this, &UMyBondageLifeRemoteWidget::HandleRowAllowGroupRequested);
	Row->OnPowerRequested.AddUniqueDynamic(this, &UMyBondageLifeRemoteWidget::HandleRowPowerRequested);
	Row->OnShockRequested.AddUniqueDynamic(this, &UMyBondageLifeRemoteWidget::HandleRowShockRequested);
	ListBox->AddChild(Row);
	Rows.Add(Row);
	Row->Configure(InEntry, InItem, InOwnerAccount, InTargetDisplayName, bInOwnRow, bHandsBlocked);
}

void UMyBondageLifeRemoteWidget::RebuildRows()
{
	if (!ListBox)
	{
		UpdateEmptyHint();
		return;
	}

	bHandsBlocked = IsHandsBlocked();

	struct FRemoteRowSpec
	{
		FMyBondageLifeRemoteRestraintEntry Entry;
		const FMyBondageLifeRestraintItem* Item = nullptr;
		FString OwnerAccount;
		FString TargetDisplayName;
		bool bOwnRow = false;
	};
	TArray<FRemoteRowSpec> DesiredRows;

	if (UMyBondageLifeAccountSubsystem* Account = GetAccount())
	{
		if (bShowOwn)
		{
			FString OwnerDisplayName = Account->GetCharacterName();
			if (const AMyBondageLifeCharacter* LocalCharacter = GetLocalCharacter())
			{
				const FString LocalName = LocalCharacter->GetCharacterName().ToString();
				if (!LocalName.IsEmpty())
				{
					OwnerDisplayName = LocalName;
				}
			}
			const TMap<int32, FString> Equipped = Account->GetEquippedRestraints();
			TArray<int32> Slots;
			Equipped.GetKeys(Slots);
			Slots.Sort();

			for (const int32 SlotIndex : Slots)
			{
				const FString* ItemId = Equipped.Find(SlotIndex);
				const FMyBondageLifeRestraintItem* Item = ItemId ? FMyBondageLifeRestraintCatalog::Find(FName(**ItemId)) : nullptr;
				if (!Item || Item->MaxGear < 1)
				{
					continue;
				}

				FMyBondageLifeRemoteRestraintEntry Entry;
				Entry.Slot = SlotIndex;
				Entry.ItemId = *ItemId;
				Entry.Gear = Account->GetEquippedRestraintGear(SlotIndex);
				Entry.AllowGroup = Account->GetEquippedRestraintAllowGroup(SlotIndex);
				Entry.bIsOn = Account->GetEquippedRestraintIsOn(SlotIndex);
				Entry.bCanControlGear = true;
				Entry.bCanChangeAllowGroup = true;
				Entry.AllowGroupMin = 1;
				Entry.AllowGroupMax = 4;

				FRemoteRowSpec Spec;
				Spec.Entry = Entry;
				Spec.Item = Item;
				Spec.TargetDisplayName = OwnerDisplayName;
				Spec.bOwnRow = true;
				DesiredRows.Add(MoveTemp(Spec));
			}
		}
		else
		{
			for (const FString& OwnerAccount : OtherAccounts)
			{
				const FString TargetDisplayName = OtherDisplayNames.FindRef(OwnerAccount);
				TArray<FMyBondageLifeRemoteRestraintEntry> Entries = Account->GetRemoteRestraintsFor(OwnerAccount);
				Entries.Sort([](const FMyBondageLifeRemoteRestraintEntry& A, const FMyBondageLifeRemoteRestraintEntry& B)
				{
					return A.Slot < B.Slot;
				});
				for (const FMyBondageLifeRemoteRestraintEntry& Entry : Entries)
				{
					// The row may expose both gear buttons and the allow-group switch.
					// Keep it when the viewer can use at least one of them.
					if (!Entry.bCanControlGear && !Entry.bCanChangeAllowGroup)
					{
						continue;
					}
					const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(FName(*Entry.ItemId));
					if (!Item || Item->MaxGear < 1)
					{
						continue;
					}

					FRemoteRowSpec Spec;
					Spec.Entry = Entry;
					Spec.Item = Item;
					Spec.OwnerAccount = OwnerAccount;
					Spec.TargetDisplayName = TargetDisplayName;
					Spec.bOwnRow = false;
					DesiredRows.Add(MoveTemp(Spec));
				}
			}
		}
	}

	// Reuse the existing row widgets whenever the list membership is unchanged.
	// Only the values inside each row change during normal Remote operations; rebuilding
	// (destroying/recreating) the whole list here made the panel visibly flicker.
	bool bSameStructure = DesiredRows.Num() == Rows.Num();
	if (bSameStructure)
	{
		for (int32 Index = 0; Index < DesiredRows.Num(); ++Index)
		{
			const UMyBondageLifeRemoteRowWidget* Row = Rows[Index];
			const FRemoteRowSpec& Spec = DesiredRows[Index];
			if (!Row
				|| Row->GetOwnerAccount() != Spec.OwnerAccount
				|| Row->GetSlot() != Spec.Entry.Slot
				|| Row->GetItemId() != Spec.Entry.ItemId)
			{
				bSameStructure = false;
				break;
			}
		}
	}

	if (!bSameStructure)
	{
		ClearListRows();
		for (const FRemoteRowSpec& Spec : DesiredRows)
		{
			if (Spec.Item)
			{
				AddRow(Spec.Entry, *Spec.Item, Spec.OwnerAccount, Spec.TargetDisplayName, Spec.bOwnRow);
			}
		}
	}
	else
	{
		for (int32 Index = 0; Index < DesiredRows.Num(); ++Index)
		{
			if (Rows[Index] && DesiredRows[Index].Item)
			{
				Rows[Index]->Configure(
					DesiredRows[Index].Entry,
					*DesiredRows[Index].Item,
					DesiredRows[Index].OwnerAccount,
					DesiredRows[Index].TargetDisplayName,
					DesiredRows[Index].bOwnRow,
					bHandsBlocked);
			}
		}
	}

	UpdateEmptyHint();
	UE_LOG(LogMyBondageLife, Log, TEXT("Remote: %d row(s), own=%d, handsBlocked=%d."),
		Rows.Num(), bShowOwn ? 1 : 0, bHandsBlocked ? 1 : 0);
}

void UMyBondageLifeRemoteWidget::UpdateEmptyHint()
{
	const bool bEmpty = Rows.Num() == 0;
	const ESlateVisibility NewVisibility = bEmpty ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	if (EmptyHint)
	{
		if (EmptyHint->GetVisibility() != NewVisibility)
		{
			EmptyHint->SetVisibility(NewVisibility);
		}
	}
	if (EmptyHintInner)
	{
		if (EmptyHintInner->GetVisibility() != NewVisibility)
		{
			EmptyHintInner->SetVisibility(NewVisibility);
		}
	}
}
