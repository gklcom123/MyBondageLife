#include "Core/MyBondageLifeGiftCard.h"

#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

namespace
{
	FString ReadGiftError(const TSharedPtr<FJsonObject>& Json)
	{
		const TSharedPtr<FJsonObject>* Error = nullptr;
		FString Code;
		if (Json && Json->TryGetObjectField(TEXT("error"), Error) && Error && *Error)
		{
			(*Error)->TryGetStringField(TEXT("code"), Code);
		}
		return Code;
	}

	bool ReadGiftItems(const FJsonObject& Json, const TCHAR* Field, TArray<FMyBondageLifeGiftItem>& Items)
	{
		const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
		if (!Json.TryGetArrayField(Field, Entries) || !Entries) { return false; }
		for (const TSharedPtr<FJsonValue>& Entry : *Entries)
		{
			const TSharedPtr<FJsonObject>* Item = nullptr;
			FString Type, Id;
			if (!Entry || !Entry->TryGetObject(Item) || !Item || !*Item ||
				!(*Item)->TryGetStringField(TEXT("itemType"), Type) ||
				!(*Item)->TryGetStringField(TEXT("itemId"), Id) || Id.IsEmpty() ||
				(Type != TEXT("outfit") && Type != TEXT("restraint")))
			{
				return false;
			}
			Items.Add({Type == TEXT("restraint"), MoveTemp(Id)});
		}
		return true;
	}

	bool ReadPreview(const TSharedPtr<FJsonObject>& Json, FMyBondageLifeGiftPreview& Preview)
	{
		FString Status;
		bool bWillConvert = false;
		const TSharedPtr<FJsonObject>* Conversion = nullptr;
		if (!Json || !Json->TryGetStringField(TEXT("status"), Status) || Status != TEXT("unused") ||
			!Json->TryGetObjectField(TEXT("conversion"), Conversion) || !Conversion || !*Conversion ||
			!(*Conversion)->TryGetBoolField(TEXT("willConvert"), bWillConvert) ||
			!Json->TryGetNumberField(TEXT("bonusCoins"), Preview.TierBonusCoins) || Preview.TierBonusCoins < 0 ||
			!Json->TryGetBoolField(TEXT("optionRequired"), Preview.bOptionRequired))
		{
			return false;
		}

		if (bWillConvert &&
			(!(*Conversion)->TryGetNumberField(TEXT("coins"), Preview.ConversionCoins) || Preview.ConversionCoins <= 0))
		{
			return false;
		}

		const TArray<TSharedPtr<FJsonValue>>* Options = nullptr;
		if (!Json->TryGetArrayField(TEXT("options"), Options) || !Options || Options->IsEmpty()) { return false; }
		TSet<FString> OptionIds;
		for (const auto& Entry : *Options)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			FMyBondageLifeGiftOption Option;
			if (!Entry || !Entry->TryGetObject(Object) || !Object || !*Object ||
				!(*Object)->TryGetStringField(TEXT("id"), Option.Id) || Option.Id.IsEmpty() ||
				OptionIds.Contains(Option.Id) || !(*Object)->TryGetStringField(TEXT("label"), Option.Label) ||
				!ReadGiftItems(*Object->Get(), TEXT("items"), Option.Items) || Option.Items.IsEmpty())
			{
				return false;
			}
			OptionIds.Add(Option.Id);
			if (Option.Label.IsEmpty()) { Option.Label = Option.Id; }
			Preview.Options.Add(MoveTemp(Option));
		}
		return Preview.bOptionRequired || Preview.Options.Num() == 1;
	}

	bool ReadReceipt(const TSharedPtr<FJsonObject>& Json, FMyBondageLifeGiftReceipt& Receipt)
	{
		bool bOk = false;
		FString Mode;
		if (!Json || !Json->TryGetBoolField(TEXT("ok"), bOk) || !bOk ||
			!Json->TryGetStringField(TEXT("mode"), Mode))
		{
			return false;
		}
		const bool bHasBonus = Mode == TEXT("items_and_coins");
		if (Mode != TEXT("items") && !bHasBonus)
		{
			return false;
		}
		return ReadGiftItems(*Json, TEXT("items"), Receipt.Items) && !Receipt.Items.IsEmpty() &&
			ReadGiftItems(*Json, TEXT("alreadyOwned"), Receipt.AlreadyOwned) &&
			(!bHasBonus || (Json->TryGetNumberField(TEXT("coinsAwarded"), Receipt.CoinsAwarded) && Receipt.CoinsAwarded > 0));
	}
}

void UMyBondageLifeAccountSubsystem::PreviewGiftCard(const FString& Code,
	TFunction<void(bool, int32, const FString&, const FMyBondageLifeGiftPreview&)> OnDone)
{
	auto Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("code"), Code);
	SendFriendApiRequest(TEXT("POST"), TEXT("/gift-cards/preview"), Body,
		[OnDone = MoveTemp(OnDone)](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			FMyBondageLifeGiftPreview Preview;
			const bool bSuccess = bOk && ReadPreview(Json, Preview);
			OnDone(bSuccess, Status, ReadGiftError(Json), Preview);
		});
}

void UMyBondageLifeAccountSubsystem::RedeemGiftCard(const FString& Code, const FString& OptionId,
	TFunction<void(bool, int32, const FString&, const FMyBondageLifeGiftReceipt&)> OnDone)
{
	auto Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("code"), Code);
	if (!OptionId.IsEmpty()) { Body->SetStringField(TEXT("optionId"), OptionId); }
	SendFriendApiRequest(TEXT("POST"), TEXT("/gift-cards/redeem"), Body,
		[WeakThis = TWeakObjectPtr(this), OnDone = MoveTemp(OnDone)](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			auto* Account = WeakThis.Get();
			if (!Account) { return; }
			FMyBondageLifeGiftReceipt Receipt;
			const bool bSuccess = bOk && ReadReceipt(Json, Receipt);
			if (bSuccess)
			{
				Account->ApplyShopBalances(Json);
				Account->OnShopChanged.Broadcast();
			}
			const FString Error = ReadGiftError(Json);
			if (bOk || Status == 0 || Error == TEXT("CODE_ALREADY_USED"))
			{
				Account->RefreshShopOwnership();
				Account->RefreshShopState();
			}
			OnDone(bSuccess, Status, Error, Receipt);
		});
}
