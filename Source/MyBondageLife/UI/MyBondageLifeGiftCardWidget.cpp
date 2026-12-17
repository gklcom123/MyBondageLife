#include "UI/MyBondageLifeGiftCardWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Core/MyBondageLifeOutfitCatalog.h"
#include "Core/MyBondageLifeRestraintCatalog.h"
#include "MyBondageLifeUIStyle.h"

namespace
{
	FString DescribeGiftError(int32 Status, const FString& Code, bool bRedeeming)
	{
		if (Code == TEXT("CODE_ALREADY_USED")) { return TEXT("这张礼品卡已经兑换过。"); }
		if (Code == TEXT("INVALID_CODE")) { return TEXT("礼品卡兑换码无效，请检查后重试。"); }
		if (Code == TEXT("GIFT_CARD_OPTION_REQUIRED") || Code == TEXT("GIFT_CARD_INVALID_OPTION"))
		{
			return TEXT("奖励选项已变更，请重新查询礼品卡。");
		}
		if (Status == 401) { return TEXT("登录已失效，请重新登录。"); }
		if (Status == 429) { return TEXT("操作过于频繁，请稍后再试。"); }
		if (bRedeeming && (Status == 0 || (Status >= 200 && Status < 300)))
		{
			return TEXT("暂时无法确认兑换结果，已请求刷新物品与票根余额。");
		}
		return TEXT("礼品兑换服务暂不可用，请稍后重试。");
	}

	FString GiftItemName(const FMyBondageLifeGiftItem& Item)
	{
		const FName Id(*Item.Id);
		FString Name;
		if (Item.bRestraint)
		{
			if (const auto* Entry = FMyBondageLifeRestraintCatalog::Find(Id)) { Name = Entry->Name; }
		}
		else if (const auto* Entry = FMyBondageLifeOutfitCatalog::Find(Id))
		{
			Name = Entry->Name;
		}
		const TCHAR* Category = Item.bRestraint ? TEXT("拘束") : TEXT("衣物");
		return Name.IsEmpty()
			? FString::Printf(TEXT("%s %s（尚未实装）"), Category, *Item.Id)
			: FString::Printf(TEXT("%s · %s"), Category, *Name);
	}

	FString GiftItemList(const TArray<FMyBondageLifeGiftItem>& Items,
		const TArray<FMyBondageLifeGiftItem>* AlreadyOwned = nullptr)
	{
		TArray<FString> Lines;
		for (const auto& Item : Items)
		{
			FString Line = GiftItemName(Item);
			if (AlreadyOwned && AlreadyOwned->Contains(Item)) { Line += TEXT("（已拥有）"); }
			Lines.Add(MoveTemp(Line));
		}
		return FString::Join(Lines, TEXT("\n"));
	}
}

void UMyBondageLifeGiftCardWidget::NativeConstruct()
{
	Super::NativeConstruct();
	W_Close->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeGiftCardWidget::Close);
	W_CheckCode->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeGiftCardWidget::PreviewCode);
	W_Confirm->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeGiftCardWidget::Confirm);
	W_Back->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeGiftCardWidget::Back);
	W_Code->OnTextCommitted.AddUniqueDynamic(this, &UMyBondageLifeGiftCardWidget::OnCodeCommitted);
	W_Choice->OnSelectionChanged.AddUniqueDynamic(this, &UMyBondageLifeGiftCardWidget::OnOptionChanged);
	W_Choice->OnGenerateWidgetEvent.BindDynamic(this, &UMyBondageLifeGiftCardWidget::GenerateChoiceLabel);
	MyBondageLifeUI::ApplyFonts(WidgetTree->RootWidget);
	MyBondageLifeUI::ApplyReadableTextInputStyle(W_Code, 21);
}

void UMyBondageLifeGiftCardWidget::Open()
{
	SetVisibility(ESlateVisibility::Visible);
	if (!bBusy) { Back(); }
}

void UMyBondageLifeGiftCardWidget::Close()
{
	if (bBusy) { return; }
	W_Code->SetText(FText::GetEmpty());
	CheckedCode.Reset();
	CheckedGift = {};
	SetVisibility(ESlateVisibility::Collapsed);
}

void UMyBondageLifeGiftCardWidget::Back()
{
	if (bBusy) { return; }
	CheckedCode.Reset();
	CheckedGift = {};
	W_Entry->SetVisibility(ESlateVisibility::Visible);
	W_Preview->SetVisibility(ESlateVisibility::Collapsed);
	ShowStatus(FString());
	SetBusy(false);
	W_Code->SetUserFocus(GetOwningPlayer());
}

void UMyBondageLifeGiftCardWidget::OnCodeCommitted(const FText&, ETextCommit::Type Method)
{
	if (Method == ETextCommit::OnEnter) { PreviewCode(); }
}

void UMyBondageLifeGiftCardWidget::PreviewCode()
{
	if (bBusy || W_Entry->GetVisibility() == ESlateVisibility::Collapsed) { return; }
	const FString Code = W_Code->GetText().ToString().TrimStartAndEnd();
	if (Code.IsEmpty())
	{
		ShowStatus(TEXT("请输入礼品卡兑换码。"), true);
		return;
	}
	auto* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>();
	if (!Account || !Account->IsLoggedIn())
	{
		ShowStatus(TEXT("请登录后再兑换。"), true);
		return;
	}

	SetBusy(true);
	ShowStatus(TEXT("正在查询礼品卡…"));
	Account->PreviewGiftCard(Code, [WeakThis = TWeakObjectPtr(this), Code](
		bool bOk, int32 Status, const FString& Error, const FMyBondageLifeGiftPreview& Preview)
		{
			if (auto* Self = WeakThis.Get())
			{
				Self->SetBusy(false);
				if (!bOk)
				{
					Self->ShowStatus(DescribeGiftError(Status, Error, false), true);
					return;
				}
				Self->CheckedCode = Code;
				Self->CheckedGift = Preview;
				Self->ShowPreview();
			}
		});
}

void UMyBondageLifeGiftCardWidget::ShowPreview()
{
	W_Entry->SetVisibility(ESlateVisibility::Collapsed);
	W_Preview->SetVisibility(ESlateVisibility::Visible);
	W_Confirm->SetVisibility(ESlateVisibility::Visible);
	W_Choice->ClearOptions();
	const bool bChoose = CheckedGift.bOptionRequired;
	W_Choice->SetVisibility(bChoose ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	FString Summary = bChoose ? TEXT("请选择一组奖励。") : TEXT("确认后将领取以下全部奖励。");
	if (CheckedGift.TierBonusCoins > 0)
	{
		Summary += FString::Printf(TEXT("\n档位奖励：%lld 时尚票根"), CheckedGift.TierBonusCoins);
	}
	if (CheckedGift.ConversionCoins > 0)
	{
		Summary += FString::Printf(TEXT("\n跨档追加：%lld 时尚票根"), CheckedGift.ConversionCoins);
	}
	if (CheckedGift.TierBonusCoins > 0 && CheckedGift.ConversionCoins > 0)
	{
		Summary += FString::Printf(TEXT("\n合计：%lld 时尚票根"), CheckedGift.TierBonusCoins + CheckedGift.ConversionCoins);
	}
	W_Summary->SetText(FText::FromString(Summary));

	TArray<FString> Sections;
	for (const auto& Option : CheckedGift.Options)
	{
		FString Label = Option.Label;
		if (W_Choice->FindOptionIndex(Label) != INDEX_NONE) { Label += TEXT(" · ") + Option.Id; }
		if (bChoose) { W_Choice->AddOption(Label); }
		Sections.Add(bChoose ? Label + TEXT("\n") + GiftItemList(Option.Items) : GiftItemList(Option.Items));
	}
	W_Rewards->SetText(FText::FromString(FString::Join(Sections, TEXT("\n\n"))));
	ShowStatus(FString());
	SetBusy(false);
}

void UMyBondageLifeGiftCardWidget::Confirm()
{
	if (bBusy || CheckedCode.IsEmpty()) { return; }
	const bool bChoose = CheckedGift.bOptionRequired;
	const int32 Index = W_Choice->GetSelectedIndex();
	if (bChoose && !CheckedGift.Options.IsValidIndex(Index)) { return; }
	auto* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>();
	if (!Account || !Account->IsLoggedIn())
	{
		ShowStatus(TEXT("请登录后再兑换。"), true);
		return;
	}

	SetBusy(true);
	ShowStatus(TEXT("正在兑换…"));
	Account->RedeemGiftCard(CheckedCode, bChoose ? CheckedGift.Options[Index].Id : FString(),
		[WeakThis = TWeakObjectPtr(this)](bool bOk, int32 Status, const FString& Error, const FMyBondageLifeGiftReceipt& Receipt)
		{
			if (auto* Self = WeakThis.Get())
			{
				Self->SetBusy(false);
				if (!bOk)
				{
					Self->Back();
					Self->ShowStatus(DescribeGiftError(Status, Error, true), true);
					return;
				}
				Self->ShowReceipt(Receipt);
			}
		});
}

void UMyBondageLifeGiftCardWidget::ShowReceipt(const FMyBondageLifeGiftReceipt& Receipt)
{
	CheckedCode.Reset();
	CheckedGift = {};
	W_Code->SetText(FText::GetEmpty());
	W_Choice->SetVisibility(ESlateVisibility::Collapsed);
	W_Confirm->SetVisibility(ESlateVisibility::Collapsed);
	W_Summary->SetText(FText::FromString(Receipt.CoinsAwarded > 0
		? FString::Printf(TEXT("物品兑换成功，获得 %lld 时尚票根。"), Receipt.CoinsAwarded)
		: FString(TEXT("兑换成功。"))));
	W_Rewards->SetText(FText::FromString(GiftItemList(Receipt.Items, &Receipt.AlreadyOwned)));
	ShowStatus(FString());
}

void UMyBondageLifeGiftCardWidget::ShowStatus(const FString& Message, bool bError)
{
	W_Status->SetText(FText::FromString(Message));
	W_Status->SetColorAndOpacity(FSlateColor(bError ? FLinearColor(1.0f, .46f, .52f) : FLinearColor(.92f, .82f, .68f)));
}

void UMyBondageLifeGiftCardWidget::SetBusy(bool bInFlight)
{
	bBusy = bInFlight;
	W_Close->SetIsEnabled(!bBusy);
	W_Back->SetIsEnabled(!bBusy);
	W_CheckCode->SetIsEnabled(!bBusy);
	W_Code->SetIsReadOnly(bBusy);
	W_Choice->SetIsEnabled(!bBusy);
	const bool bNeedsSelection = CheckedGift.bOptionRequired;
	W_Confirm->SetIsEnabled(!bBusy && !CheckedCode.IsEmpty() &&
		(!bNeedsSelection || CheckedGift.Options.IsValidIndex(W_Choice->GetSelectedIndex())));
}

void UMyBondageLifeGiftCardWidget::OnOptionChanged(FString, ESelectInfo::Type)
{
	SetBusy(bBusy);
}

UWidget* UMyBondageLifeGiftCardWidget::GenerateChoiceLabel(FString Option)
{
	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
	Label->SetFont(MyBondageLifeUI::Font(17));
	Label->SetText(FText::FromString(Option.IsEmpty() ? FString(TEXT("选择一组奖励")) : Option));
	return Label;
}
