#include "MyBondageLifeRedeemCodeWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "HAL/PlatformProcess.h"
#include "MyBondageLifeUIStyle.h"

namespace
{
	constexpr TCHAR AfdianShopUrl[] = TEXT("https://afdian.com/a/whitedogg?tab=shop");

	FString DescribeRedeemError(int32 Status, const FString& Code)
	{
		if (Code == TEXT("CODE_ALREADY_USED")) { return TEXT("这个兑换码已经使用过。"); }
		if (Code == TEXT("INVALID_CODE")) { return TEXT("兑换码无效，请检查后重试。"); }
		if (Code == TEXT("CODE_EXPIRED")) { return TEXT("这个兑换码已过期。"); }
		if (Status == 429) { return TEXT("尝试次数过多，请稍后再试。"); }
		if (Status == 401) { return TEXT("登录已失效，请重新登录后再兑换。"); }
		if (Status == 0) { return TEXT("暂时无法确认兑换结果，请稍后查看余额或重试。"); }
		return TEXT("兑换服务暂不可用，请稍后重试。");
	}
}

void UMyBondageLifeRedeemCodeWidget::NativeConstruct()
{
	Super::NativeConstruct();
	W_Redeem->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRedeemCodeWidget::SubmitCode);
	W_Code->OnTextCommitted.AddUniqueDynamic(this, &UMyBondageLifeRedeemCodeWidget::HandleCodeCommitted);
	W_BuyCode->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRedeemCodeWidget::OpenAfdianShop);
	W_Close->OnClicked.AddUniqueDynamic(this, &UMyBondageLifeRedeemCodeWidget::Close);
	MyBondageLifeUI::ApplyFonts(WidgetTree->RootWidget);
	MyBondageLifeUI::ApplyReadableTextInputStyle(W_Code);
	FEditableTextBoxStyle InputStyle = W_Code->GetWidgetStyle();
	InputStyle.TextStyle.SetFont(MyBondageLifeUI::Font(21));
	W_Code->SetWidgetStyle(InputStyle);
	if (auto* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>())
	{
		Account->OnShopChanged.AddUniqueDynamic(this, &UMyBondageLifeRedeemCodeWidget::UpdateBalance);
	}
}

void UMyBondageLifeRedeemCodeWidget::Open()
{
	SetVisibility(ESlateVisibility::Visible);
	UpdateBalance();
	if (!bRequestInFlight) { W_Code->SetUserFocus(GetOwningPlayer()); }
}

void UMyBondageLifeRedeemCodeWidget::Close()
{
	SetVisibility(ESlateVisibility::Collapsed);
}

void UMyBondageLifeRedeemCodeWidget::UpdateBalance()
{
	const auto* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>();
	if (Account)
	{
		W_Balance->SetText(FText::FromString(FString::Printf(TEXT("外观币余额  %lld"), Account->GetSupporterCoinBalance())));
	}
}

void UMyBondageLifeRedeemCodeWidget::ShowMessage(const FString& Text, bool bError)
{
	W_Status->SetColorAndOpacity(FSlateColor(bError ? FLinearColor(1.0f, .46f, .52f) : FLinearColor(.92f, .82f, .68f)));
	W_Status->SetText(FText::FromString(Text));
}

void UMyBondageLifeRedeemCodeWidget::SetRequestInFlight(bool bInFlight)
{
	bRequestInFlight = bInFlight;
	W_Redeem->SetIsEnabled(!bInFlight);
	W_Code->SetIsReadOnly(bInFlight);
}

void UMyBondageLifeRedeemCodeWidget::HandleCodeCommitted(const FText& Text, ETextCommit::Type CommitMethod)
{
	if (CommitMethod == ETextCommit::OnEnter) { SubmitCode(); }
}

void UMyBondageLifeRedeemCodeWidget::SubmitCode()
{
	if (bRequestInFlight) { return; }
	const FString Code = W_Code->GetText().ToString().TrimStartAndEnd();
	if (Code.IsEmpty())
	{
		ShowMessage(TEXT("请输入兑换码。"), true);
		return;
	}
	auto* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>();
	if (!Account || !Account->IsLoggedIn())
	{
		ShowMessage(TEXT("请登录后再兑换。"), true);
		return;
	}

	SetRequestInFlight(true);
	ShowMessage(TEXT("正在兑换…"), false);
	Account->RedeemWalletCode(Code,
		[WeakThis = TWeakObjectPtr<UMyBondageLifeRedeemCodeWidget>(this)]
		(bool bSuccess, int32 Status, int64 Amount, const FString& Currency, const FString& Error)
		{
			auto* Self = WeakThis.Get();
			if (!Self) { return; }
			Self->SetRequestInFlight(false);
			Self->UpdateBalance();
			if (!bSuccess)
			{
				Self->ShowMessage(DescribeRedeemError(Status, Error), true);
				return;
			}
			Self->W_Code->SetText(FText::GetEmpty());
			const TCHAR* Unit = Currency == TEXT("supporter_coin") ? TEXT("外观币") : TEXT("金币");
			Self->ShowMessage(FString::Printf(TEXT("兑换成功，获得 %lld %s。"), Amount, Unit), false);
		});
}

void UMyBondageLifeRedeemCodeWidget::OpenAfdianShop()
{
	FString Error;
	FPlatformProcess::LaunchURL(AfdianShopUrl, nullptr, &Error);
	if (!Error.IsEmpty()) { ShowMessage(TEXT("无法打开浏览器，请稍后再试。"), true); }
}
