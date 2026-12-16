#include "MyBondageLifePatreonWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformProcess.h"
#include "MyBondageLifeUIStyle.h"
#include "TimerManager.h"

namespace
{
	FString ReadString(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key)
	{
		FString Value;
		if (Object) { Object->TryGetStringField(Key, Value); }
		return Value;
	}

	FString DisplayDate(const FString& Timestamp)
	{
		if (Timestamp.IsEmpty()) { return TEXT("—"); }
		return Timestamp.Left(10);
	}

	FString ErrorMessage(int32 HttpStatus, const TSharedPtr<FJsonObject>& Response)
	{
		const TSharedPtr<FJsonObject>* Error = nullptr;
		const FString Code = Response && Response->TryGetObjectField(TEXT("error"), Error)
			? ReadString(*Error, TEXT("code")) : FString();
		if (HttpStatus == 0) { return TEXT("连接失败，请稍后重试。"); }
		if (HttpStatus == 401) { return TEXT("登录已失效，请重新登录。"); }
		if (HttpStatus == 429) { return TEXT("操作过于频繁，请稍后重试。"); }
		if (Code == TEXT("PATREON_ALREADY_LINKED")) { return TEXT("此游戏账号已绑定 Patreon。"); }
		if (Code == TEXT("LINK_TRANSFER_REVIEW_REQUIRED")) { return TEXT("此 Patreon 账号已有绑定记录，请联系客服复核。"); }
		if (Code == TEXT("LINK_REQUEST_EXPIRED")) { return TEXT("绑定请求已过期，请重新发起。"); }
		if (HttpStatus == 404 || HttpStatus == 503) { return TEXT("Patreon 服务暂不可用，请稍后重试。"); }
		return Code.IsEmpty() ? TEXT("操作失败，请稍后重试。") : FString::Printf(TEXT("操作失败（%s）"), *Code);
	}
}

void UMyBondageLifePatreonWidget::NativeConstruct()
{
	Super::NativeConstruct();
	W_Link->OnClicked.AddUniqueDynamic(this, &UMyBondageLifePatreonWidget::StartLink);
	W_Confirm->OnClicked.AddUniqueDynamic(this, &UMyBondageLifePatreonWidget::ConfirmLink);
	W_Refresh->OnClicked.AddUniqueDynamic(this, &UMyBondageLifePatreonWidget::RefreshMembership);
	W_Unlink->OnClicked.AddUniqueDynamic(this, &UMyBondageLifePatreonWidget::Unlink);
	W_HistoryButton->OnClicked.AddUniqueDynamic(this, &UMyBondageLifePatreonWidget::LoadHistory);
	W_Close->OnClicked.AddUniqueDynamic(this, &UMyBondageLifePatreonWidget::Close);
	MyBondageLifeUI::ApplyFonts(WidgetTree->RootWidget);
}

void UMyBondageLifePatreonWidget::NativeDestruct()
{
	bOpen = false;
	++ViewGeneration;
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(PollTimer); }
	Super::NativeDestruct();
}

void UMyBondageLifePatreonWidget::Open()
{
	if (bOpen) { return; }
	bOpen = true;
	bBusy = false;
	bStatusKnown = false;
	RestoreUnlinkPrompt();
	SetVisibility(ESlateVisibility::Visible);
	SetNotice(LinkRequestId.IsEmpty() ? TEXT("正在查询会员状态…") : TEXT("请在浏览器完成授权后返回游戏。"));
	QueryStatus();
	GetWorld()->GetTimerManager().SetTimer(PollTimer, this, &UMyBondageLifePatreonWidget::Poll, 3.0f, true);
}

void UMyBondageLifePatreonWidget::Close()
{
	bOpen = false;
	bBusy = false;
	++ViewGeneration;
	GetWorld()->GetTimerManager().ClearTimer(PollTimer);
	SetVisibility(ESlateVisibility::Collapsed);
}

void UMyBondageLifePatreonWidget::SetNotice(const FString& Text)
{
	W_Notice->SetText(FText::FromString(Text));
}

void UMyBondageLifePatreonWidget::RestoreUnlinkPrompt()
{
	bConfirmingUnlink = false;
	W_UnlinkLabel->SetText(FText::FromString(TEXT("解绑")));
}

void UMyBondageLifePatreonWidget::RefreshButtons()
{
	const bool bHasRequest = !LinkRequestId.IsEmpty();
	W_Link->SetVisibility(bLinked ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	W_Link->SetIsEnabled(bStatusKnown && !bBusy && !bHasRequest);
	W_Confirm->SetVisibility(bAwaitingConfirmation ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	W_Confirm->SetIsEnabled(!bBusy && bHasRequest);
	W_Unlink->SetVisibility(bLinked ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	W_Unlink->SetIsEnabled(!bBusy);
	W_Refresh->SetIsEnabled(!bBusy && !bHasRequest && (!bLinked || FPlatformTime::Seconds() >= RefreshAvailableAt));
	W_HistoryButton->SetIsEnabled(!bBusy);
}

void UMyBondageLifePatreonWidget::Request(const TCHAR* Verb, const FString& Path, const TSharedPtr<FJsonObject>& Body, FResponse OnDone)
{
	bBusy = true;
	RefreshButtons();
	auto* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>();
	check(Account);
	Account->SendFriendApiRequest(Verb, Path, Body,
		[WeakThis = TWeakObjectPtr<UMyBondageLifePatreonWidget>(this), Generation = ViewGeneration, OnDone = MoveTemp(OnDone)]
		(bool bOk, int32 HttpStatus, const TSharedPtr<FJsonObject>& Json)
		{
			auto* Self = WeakThis.Get();
			if (!Self || !Self->bOpen || Self->ViewGeneration != Generation) { return; }
			Self->bBusy = false;
			OnDone(bOk && Json.IsValid(), HttpStatus, Json);
			Self->RefreshButtons();
		});
}

void UMyBondageLifePatreonWidget::QueryStatus()
{
	Request(TEXT("GET"), TEXT("/account/patreon"), nullptr,
		[this](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			if (!bOk) { SetNotice(ErrorMessage(Status, Json)); return; }
			bool bActive = false;
			Json->TryGetBoolField(TEXT("active"), bActive);
			bLinked = bActive;
			bStatusKnown = true;
			const FString Identity = ReadString(Json, TEXT("identityLabel"));
			W_Identity->SetText(FText::FromString(bLinked
				? FString::Printf(TEXT("已绑定 · %s"), *Identity) : TEXT("尚未绑定 Patreon")));
			const TArray<TSharedPtr<FJsonValue>>* Tiers = nullptr;
			FString Tier;
			if (bLinked && Json->TryGetArrayField(TEXT("tierIds"), Tiers) && Tiers)
			{
				for (const auto& Value : *Tiers)
				{
					FString Id;
					if (!Value || !Value->TryGetString(Id)) { continue; }
					if (Id == TEXT("30318831")) { Tier = TEXT("高级支持者"); break; }
					if (Id == TEXT("30318826")) { Tier = TEXT("支持者"); }
				}
			}
			const FString Membership = ReadString(Json, TEXT("patronStatus"));
			const FString Charge = ReadString(Json, TEXT("lastChargeStatus"));
			FString Payment = TEXT("待核验");
			if (Charge == TEXT("Paid")) { Payment = TEXT("已付款"); }
			else if (Charge == TEXT("Declined")) { Payment = TEXT("扣款失败"); }
			else if (Charge == TEXT("Refunded") || Charge == TEXT("Refunded by Patreon")) { Payment = TEXT("已退款"); }
			W_Membership->SetText(FText::FromString(bLinked ? FString::Printf(
				TEXT("会员等级  %s    付款状态  %s\n最近扣款  %s    下次扣款  %s（UTC）"),
				Tier.IsEmpty() ? (Membership.IsEmpty() ? TEXT("待同步") : TEXT("无指定等级")) : *Tier,
				*Payment, *DisplayDate(ReadString(Json, TEXT("lastChargeDate"))),
				*DisplayDate(ReadString(Json, TEXT("nextChargeDate")))) : TEXT("绑定后可查看会员等级与账期。")));
			int64 Coins = 0;
			Json->TryGetNumberField(TEXT("supporterCoinBalance"), Coins);
			const TSharedPtr<FJsonObject>* Grant = nullptr;
			int64 LastCoins = 0;
			FString LastGrant;
			if (Json->TryGetObjectField(TEXT("lastGrant"), Grant) && Grant && (*Grant)->TryGetNumberField(TEXT("coins"), LastCoins))
			{
				LastGrant = FString::Printf(TEXT("    最近入账  +%lld（%s）"), LastCoins,
					*DisplayDate(ReadString(*Grant, TEXT("createdAt"))));
			}
			W_Balance->SetText(FText::FromString(FString::Printf(TEXT("外观币余额  %lld%s"), Coins, *LastGrant)));
			const FString Sync = ReadString(Json, TEXT("syncStatus"));
			const bool bSyncing = Sync == TEXT("pending") || Sync == TEXT("processing");
			FString SyncText = bSyncing ? TEXT("正在同步会员资料") : Sync == TEXT("failed") ? TEXT("同步失败，可稍后重新同步") : TEXT("会员资料");
			if (bLinked)
			{
				SyncText += FString::Printf(TEXT("    最近核验  %s（UTC）"), *DisplayDate(ReadString(Json, TEXT("verifiedAt"))));
			}
			W_Status->SetText(FText::FromString(bLinked ? SyncText : TEXT("在浏览器授权后，请回到游戏确认绑定。")));
			if (!bSyncing) { SyncDeadline = 0; }
			if (LinkRequestId.IsEmpty())
			{
				SetNotice(bSyncing ? TEXT("同步任务已提交，可稍后回来查看。") : FString());
			}
		});
}

void UMyBondageLifePatreonWidget::StartLink()
{
	RestoreUnlinkPrompt();
	SetNotice(TEXT("正在准备 Patreon 授权…"));
	Request(TEXT("POST"), TEXT("/account/patreon/link/start"), nullptr,
		[this](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			if (!bOk) { SetNotice(ErrorMessage(Status, Json)); return; }
			const FString RequestId = ReadString(Json, TEXT("requestId"));
			const FString Url = ReadString(Json, TEXT("authorizationUrl"));
			FGuid Parsed;
			if (!FGuid::ParseExact(RequestId, EGuidFormats::DigitsWithHyphens, Parsed) ||
				!Url.StartsWith(TEXT("https://www.patreon.com/oauth2/authorize?"), ESearchCase::CaseSensitive) ||
				Url.Contains(TEXT("\r")) || Url.Contains(TEXT("\n")))
			{
				SetNotice(TEXT("服务端返回的授权信息无效。"));
				return;
			}
			FDateTime Expiry;
			const FString ExpiryText = ReadString(Json, TEXT("expiresAt"));
			const double Remaining = FDateTime::ParseIso8601(*ExpiryText, Expiry)
				? FMath::Clamp((Expiry - FDateTime::UtcNow()).GetTotalSeconds(), 0.0, 600.0) : 600.0;
			LinkRequestId = RequestId;
			LinkDeadline = FPlatformTime::Seconds() + Remaining;
			FString Error;
			FPlatformProcess::LaunchURL(*Url, nullptr, &Error);
			if (!Error.IsEmpty())
			{
				LinkRequestId.Reset();
				SetNotice(TEXT("无法打开浏览器，请重新发起绑定。"));
				return;
			}
			SetNotice(TEXT("请在浏览器完成授权，然后返回游戏。"));
		});
}

void UMyBondageLifePatreonWidget::Poll()
{
	if (!bOpen || bBusy) { return; }
	RefreshButtons();
	const double Now = FPlatformTime::Seconds();
	if (!LinkRequestId.IsEmpty())
	{
		if (Now >= LinkDeadline)
		{
			LinkRequestId.Reset();
			bAwaitingConfirmation = false;
			SetNotice(TEXT("绑定请求已过期，请重新发起。"));
			RefreshButtons();
			return;
		}
		if (bAwaitingConfirmation) { return; }
		Request(TEXT("GET"), TEXT("/account/patreon/link/requests/") + LinkRequestId, nullptr,
			[this](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
			{
				if (!bOk)
				{
					if (Status == 404 || Status == 401) { LinkRequestId.Reset(); }
					SetNotice(ErrorMessage(Status, Json));
					return;
				}
				const FString State = ReadString(Json, TEXT("status"));
				if (State == TEXT("pending")) { return; }
				if (State == TEXT("awaiting_confirmation"))
				{
					bAwaitingConfirmation = true;
					SetNotice(FString::Printf(TEXT("浏览器已授权「%s」，请核对后确认绑定。"), *ReadString(Json, TEXT("identityLabel"))));
					return;
				}
				LinkRequestId.Reset();
				if (State == TEXT("linked")) { QueryStatus(); return; }
				SetNotice(TEXT("授权已结束或过期，请重新发起绑定。"));
			});
	}
	else if (Now < SyncDeadline && Now >= NextSyncPoll)
	{
		NextSyncPoll = Now + 6;
		QueryStatus();
	}
}

void UMyBondageLifePatreonWidget::ConfirmLink()
{
	auto Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("requestId"), LinkRequestId);
	Request(TEXT("POST"), TEXT("/account/patreon/link/confirm"), Body,
		[this](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			if (!bOk)
			{
				if (Status >= 400 && Status < 500)
				{
					LinkRequestId.Reset();
					bAwaitingConfirmation = false;
				}
				SetNotice(ErrorMessage(Status, Json));
				return;
			}
			LinkRequestId.Reset();
			bAwaitingConfirmation = false;
			RefreshAvailableAt = 0;
			SyncDeadline = FPlatformTime::Seconds() + 90;
			NextSyncPoll = FPlatformTime::Seconds() + 6;
			QueryStatus();
		});
}

void UMyBondageLifePatreonWidget::RefreshMembership()
{
	RestoreUnlinkPrompt();
	if (!bLinked) { QueryStatus(); return; }
	Request(TEXT("POST"), TEXT("/account/patreon/refresh"), nullptr,
		[this](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			if (bOk || Status == 429) { RefreshAvailableAt = FPlatformTime::Seconds() + 60; }
			if (!bOk) { SetNotice(ErrorMessage(Status, Json)); return; }
			SyncDeadline = FPlatformTime::Seconds() + 90;
			NextSyncPoll = FPlatformTime::Seconds() + 6;
			SetNotice(TEXT("已请求同步，稍后将更新会员资料。"));
		});
}

void UMyBondageLifePatreonWidget::Unlink()
{
	if (!bConfirmingUnlink)
	{
		bConfirmingUnlink = true;
		W_UnlinkLabel->SetText(FText::FromString(TEXT("确认解绑")));
		SetNotice(TEXT("解绑会停止后续会员发放，已到账的外观币与购买记录保留。"));
		return;
	}
	RestoreUnlinkPrompt();
	auto Body = MakeShared<FJsonObject>();
	Body->SetBoolField(TEXT("confirm"), true);
	Request(TEXT("DELETE"), TEXT("/account/patreon/link"), Body,
		[this](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			if (!bOk) { SetNotice(ErrorMessage(Status, Json)); return; }
			SyncDeadline = 0;
			QueryStatus();
		});
}

void UMyBondageLifePatreonWidget::LoadHistory()
{
	RestoreUnlinkPrompt();
	Request(TEXT("GET"), TEXT("/wallet/supporter-coin/transactions"), nullptr,
		[this](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			if (!bOk) { SetNotice(ErrorMessage(Status, Json)); return; }
			W_History->ClearChildren();
			const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
			if (!Json->TryGetArrayField(TEXT("transactions"), Entries) || !Entries || Entries->IsEmpty())
			{
				SetNotice(TEXT("暂无外观币流水。"));
				return;
			}
			for (const auto& Value : *Entries)
			{
				const TSharedPtr<FJsonObject>* Entry = nullptr;
				if (!Value || !Value->TryGetObject(Entry) || !Entry) { continue; }
				int64 Amount = 0;
				int64 Balance = 0;
				(*Entry)->TryGetNumberField(TEXT("amount"), Amount);
				(*Entry)->TryGetNumberField(TEXT("balanceAfter"), Balance);
				const FString Reason = ReadString(*Entry, TEXT("reason"));
				const TCHAR* Label = Reason == TEXT("patreon_reward") ? TEXT("会员发放")
					: Amount < 0 ? TEXT("支出") : TEXT("入账");
				auto* Row = WidgetTree->ConstructWidget<UTextBlock>();
				Row->SetFont(MyBondageLifeUI::Font(16));
				Row->SetText(FText::FromString(FString::Printf(TEXT("%s    %s    %+lld    余额 %lld"),
					*DisplayDate(ReadString(*Entry, TEXT("createdAt"))), Label, Amount, Balance)));
				W_History->AddChild(Row);
			}
			W_History->ScrollToStart();
			SetNotice(TEXT("已加载最近的外观币流水（UTC）。"));
		});
}
