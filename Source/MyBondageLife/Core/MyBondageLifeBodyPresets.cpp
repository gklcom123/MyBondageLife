// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeAccountSubsystem.h"

#include "Containers/StringConv.h"
#include "Core/MyBondageLifeOutfitCatalog.h"
#include "Dom/JsonObject.h"
#include "MyBondageLifeCharacter.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const TCHAR* PresetsPath(bool bOutfit)
	{
		return bOutfit ? TEXT("/users/me/outfit-presets") : TEXT("/users/me/body-presets");
	}

	bool ReadInteger(const FJsonObject& Json, const TCHAR* Field, int32& Out)
	{
		double Value = 0.0;
		if (!Json.TryGetNumberField(Field, Value) || !FMath::IsFinite(Value)
			|| Value < MIN_int32 || Value > MAX_int32 || FMath::TruncToDouble(Value) != Value)
		{
			return false;
		}
		Out = static_cast<int32>(Value);
		return true;
	}

	bool ReadBodyProfile(const FJsonObject& Json, FMyBondageLifeBodyProfile& Out)
	{
		if (!Json.TryGetNumberField(TEXT("heightScale"), Out.HeightScale))
		{
			return false;
		}
		return ReadInteger(Json, TEXT("hairIndex"), Out.HairIndex)
			&& ReadInteger(Json, TEXT("skinId"), Out.SkinId)
			&& ReadInteger(Json, TEXT("skinColorIndex"), Out.SkinColorIndex)
			&& ReadInteger(Json, TEXT("makeupIndex"), Out.MakeupIndex)
			&& ReadInteger(Json, TEXT("eyeIndex"), Out.EyeIndex)
			&& ReadInteger(Json, TEXT("breastIndex"), Out.BreastIndex)
			&& ReadInteger(Json, TEXT("waistIndex"), Out.WaistIndex)
			&& ReadInteger(Json, TEXT("thighIndex"), Out.ThighIndex)
			&& (!Json.HasField(TEXT("buttIndex")) || ReadInteger(Json, TEXT("buttIndex"), Out.ButtIndex))
			&& ReadInteger(Json, TEXT("shoulderIndex"), Out.ShoulderIndex)
			&& ReadInteger(Json, TEXT("idlePose"), Out.IdlePose)
			&& ReadInteger(Json, TEXT("walkPose"), Out.WalkPose)
			&& Out.IsValid();
	}

	FText InvalidOutfitPreset()
	{
		return FText::FromString(TEXT("这套衣物预设包含未拥有或已失效的衣物。请移除该衣物后重新保存预设。"));
	}

	FText GetPresetError(bool bOutfit, int32 Status, const TSharedPtr<FJsonObject>& Json)
	{
		const TSharedPtr<FJsonObject>* Error = nullptr;
		FString Code;
		if (Json && Json->TryGetObjectField(TEXT("error"), Error) && Error && Error->IsValid())
		{
			(*Error)->TryGetStringField(TEXT("code"), Code);
		}
		if (Code == TEXT("BODY_PROFILE_NOT_SAVED"))
		{
			return FText::FromString(TEXT("有身体设置未保存成功，请重新调整后再保存预设。"));
		}
		if (Code == TEXT("BODY_PRESET_NOT_FOUND"))
		{
			return FText::FromString(TEXT("该槽位的身体数据已不存在。"));
		}
		if (Code == TEXT("BODY_PRESET_INVALID"))
		{
			return FText::FromString(TEXT("这套身体数据已失效，请重新保存。"));
		}
		if (Code == TEXT("OUTFIT_PRESET_NOT_FOUND"))
		{
			return FText::FromString(TEXT("该槽位的衣物预设已不存在。"));
		}
		if (Code == TEXT("OUTFIT_PRESET_INVALID"))
		{
			return InvalidOutfitPreset();
		}
		if (Status == 401)
		{
			return FText::FromString(TEXT("登录已失效，请重新登录。"));
		}
		return FText::FromString(bOutfit ? TEXT("衣物预设操作失败，请重试。") : TEXT("身体预设操作失败，请重试。"));
	}

	FText InvalidPresetResponse(bool bOutfit)
	{
		return FText::FromString(bOutfit ? TEXT("无法读取服务端返回的衣物预设数据。")
			: TEXT("无法读取服务端返回的身体预设数据。"));
	}
}

bool FMyBondageLifeBodyProfile::IsValid() const
{
	constexpr float Heights[] = {0.9f, 0.95f, 1.0f, 1.05f, 1.1f};
	bool bValidHeight = false;
	for (float Height : Heights)
	{
		bValidHeight |= FMath::IsNearlyEqual(HeightScale, Height, 1.e-6f);
	}
	return bValidHeight
		&& FMath::IsWithinInclusive(HairIndex, 1, 64)
		&& FMath::IsWithinInclusive(SkinId, 1, 64)
		&& FMath::IsWithinInclusive(SkinColorIndex, 1, 64)
		&& FMath::IsWithinInclusive(MakeupIndex, 1, 64)
		&& FMath::IsWithinInclusive(EyeIndex, 1, 64)
		&& FMath::IsWithinInclusive(BreastIndex, 0, 3)
		&& FMath::IsWithinInclusive(WaistIndex, 0, 2)
		&& FMath::IsWithinInclusive(ThighIndex, 0, 2)
		&& FMath::IsWithinInclusive(ButtIndex, 0, 2)
		&& FMath::IsWithinInclusive(ShoulderIndex, 0, 1)
		&& FMath::IsWithinInclusive(IdlePose, 0, 2)
		&& FMath::IsWithinInclusive(WalkPose, 0, 1);
}

void UMyBondageLifeAccountSubsystem::QueueBodyRequest(const FString& Verb, const FString& Path,
	const TSharedPtr<FJsonObject>& Payload, FBodyRequestCallback OnDone)
{
	BodyRequests.Add({Verb, Path, Payload, MoveTemp(OnDone)});
	SendNextBodyRequest();
}

void UMyBondageLifeAccountSubsystem::SendNextBodyRequest()
{
	if (bBodyRequestInFlight || BodyRequests.IsEmpty())
	{
		return;
	}

	FQueuedBodyRequest Request = MoveTemp(BodyRequests[0]);
	BodyRequests.RemoveAt(0);
	bBodyRequestInFlight = true;
	const uint64 Generation = AccountSessionGeneration;
	auto Finish = [this, Generation, Request](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
	{
		if (bOk && Request.Verb == TEXT("PATCH") && Request.Payload && Request.Payload->HasField(TEXT("buttIndex")))
		{
			int32 SavedIndex = INDEX_NONE;
			bOk = Json && ReadInteger(*Json, TEXT("buttIndex"), SavedIndex)
				&& SavedIndex == Request.Payload->GetIntegerField(TEXT("buttIndex"));
		}
		if (Request.Verb == TEXT("PATCH") && Request.Payload)
		{
			for (const auto& Field : Request.Payload->Values)
			{
				const FString FieldName(MakeStringView(Field.Key));
				if (bOk)
				{
					UnsavedBodyFields.Remove(FieldName);
				}
				else
				{
					UnsavedBodyFields.Add(FieldName);
				}
			}
		}
		Request.OnDone(bOk, Status, Json);
		if (Generation == AccountSessionGeneration)
		{
			bBodyRequestInFlight = false;
			SendNextBodyRequest();
		}
	};

	// Save only after earlier profile edits have finished, and refuse a stale snapshot
	// if an edit failed without a later successful write to the same field.
	if (Request.Verb == TEXT("PUT") && !UnsavedBodyFields.IsEmpty())
	{
		const TSharedRef<FJsonObject> Error = MakeShared<FJsonObject>();
		Error->SetStringField(TEXT("code"), TEXT("BODY_PROFILE_NOT_SAVED"));
		const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
		Payload->SetObjectField(TEXT("error"), Error);
		Finish(false, 409, Payload);
		return;
	}
	SendFriendApiRequest(Request.Verb, Request.Path, Request.Payload, MoveTemp(Finish));
}

void UMyBondageLifeAccountSubsystem::ListPresets(bool bOutfit,
	TFunction<void(const TArray<FString>&, const FText&)> OnDone)
{
	auto OnResponse = [this, bOutfit, OnDone = MoveTemp(OnDone)](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			const TArray<TSharedPtr<FJsonValue>>* Slots = nullptr;
			if (!bOk || !Json || !Json->TryGetArrayField(TEXT("slots"), Slots) || Slots->Num() != BodyPresetSlotCount)
			{
				OnDone({}, bOk ? InvalidPresetResponse(bOutfit) : GetPresetError(bOutfit, Status, Json));
				return;
			}

			TArray<FString> Names;
			Names.SetNum(BodyPresetSlotCount);
			TSet<int32> SeenSlots;
			TMap<int32, TArray<FName>> ItemIdsBySlot;
			for (const TSharedPtr<FJsonValue>& Entry : *Slots)
			{
				const TSharedPtr<FJsonObject>* Row = nullptr;
				int32 Slot = INDEX_NONE;
				if (!Entry || !Entry->TryGetObject(Row) || !Row || !Row->IsValid()
					|| !ReadInteger(**Row, TEXT("slot"), Slot) || !Names.IsValidIndex(Slot) || SeenSlots.Contains(Slot))
				{
					OnDone({}, InvalidPresetResponse(bOutfit));
					return;
				}
				if (!(*Row)->HasTypedField<EJson::Null>(TEXT("name")) && !(*Row)->TryGetStringField(TEXT("name"), Names[Slot]))
				{
					OnDone({}, InvalidPresetResponse(bOutfit));
					return;
				}
				SeenSlots.Add(Slot);

				// The current service may omit itemIds and validate on apply.
				const TArray<TSharedPtr<FJsonValue>>* ItemIds = nullptr;
				if (bOutfit && !Names[Slot].IsEmpty() && (*Row)->TryGetArrayField(TEXT("itemIds"), ItemIds) && ItemIds)
				{
					TArray<FName> ParsedIds;
					for (const auto& Value : *ItemIds)
					{
						FString ItemId;
						if (!Value || !Value->TryGetString(ItemId) || ItemId.IsEmpty())
						{
							OnDone({}, InvalidPresetResponse(true));
							return;
						}
						ParsedIds.Add(FName(*ItemId));
					}
					ItemIdsBySlot.Add(Slot, MoveTemp(ParsedIds));
				}
			}
			if (bOutfit) { OutfitPresetItemIds = MoveTemp(ItemIdsBySlot); }
			OnDone(Names, FText::GetEmpty());
		};
	if (bOutfit)
	{
		SendFriendApiRequest(TEXT("GET"), PresetsPath(true), nullptr, MoveTemp(OnResponse));
	}
	else
	{
		QueueBodyRequest(TEXT("GET"), PresetsPath(false), nullptr, MoveTemp(OnResponse));
	}
}

void UMyBondageLifeAccountSubsystem::FinishOutfitColorWrite()
{
	if (PendingOutfitColorWrites > 0)
	{
		--PendingOutfitColorWrites;
	}
	if (PendingOutfitColorWrites > 0 || AfterOutfitColorWrites.IsEmpty())
	{
		return;
	}

	TArray<TFunction<void()>> Pending = MoveTemp(AfterOutfitColorWrites);
	AfterOutfitColorWrites.Reset();
	for (TFunction<void()>& Next : Pending)
	{
		if (Next)
		{
			Next();
		}
	}
}

void UMyBondageLifeAccountSubsystem::WhenOutfitColorWritesSettled(TFunction<void()> Next)
{
	if (PendingOutfitColorWrites <= 0)
	{
		if (Next)
		{
			Next();
		}
		return;
	}
	AfterOutfitColorWrites.Add(MoveTemp(Next));
}

void UMyBondageLifeAccountSubsystem::ChangePreset(bool bOutfit, EMyBondageLifeBodyPresetAction Action, int32 Slot,
	const FString& Name, TFunction<void(const FString&, const FText&)> OnDone)
{
	if (Slot < 0 || Slot >= BodyPresetSlotCount)
	{
		OnDone({}, InvalidPresetResponse(bOutfit));
		return;
	}

	FString Verb;
	FString Path = FString::Printf(TEXT("%s/%d"), PresetsPath(bOutfit), Slot);
	TSharedPtr<FJsonObject> Body;
	switch (Action)
	{
	case EMyBondageLifeBodyPresetAction::Save:
	{
		const FString Trimmed = Name.TrimStartAndEnd();
		if (Trimmed.IsEmpty() || FTCHARToUTF32(*Trimmed).Length() > BodyPresetNameLimit)
		{
			OnDone({}, FText::FromString(TEXT("请输入 1 至 8 个字符。")));
			return;
		}
		Verb = TEXT("PUT");
		Body = MakeShared<FJsonObject>();
		Body->SetStringField(TEXT("name"), Trimmed);
		break;
	}
	case EMyBondageLifeBodyPresetAction::Apply:
		if (bOutfit)
		{
			if (const auto* ItemIds = OutfitPresetItemIds.Find(Slot))
			{
				for (FName Id : *ItemIds)
				{
					if (!OwnsOutfit(Id))
					{
						RefreshShopOwnership();
						OnDone({}, InvalidOutfitPreset());
						return;
					}
				}
			}
		}
		Verb = TEXT("POST");
		Path += TEXT("/apply");
		break;
	case EMyBondageLifeBodyPresetAction::Clear:
		Verb = TEXT("DELETE");
		break;
	}

	auto OnResponse = [this, bOutfit, Action, Slot, OnDone = MoveTemp(OnDone)](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			if (!bOk)
			{
				if (bOutfit && Action == EMyBondageLifeBodyPresetAction::Apply && Status == 409)
				{
					RefreshShopOwnership();
				}
				OnDone({}, GetPresetError(bOutfit, Status, Json));
				return;
			}
			if (bOutfit && Action != EMyBondageLifeBodyPresetAction::Apply)
			{
				OutfitPresetItemIds.Remove(Slot);
			}

			int32 ReturnedSlot = INDEX_NONE;
			FString SavedName;
			const bool bClear = Action == EMyBondageLifeBodyPresetAction::Clear;
			if (!Json || !ReadInteger(*Json, TEXT("slot"), ReturnedSlot) || ReturnedSlot != Slot
				|| !(bClear ? Json->HasTypedField<EJson::Null>(TEXT("name"))
					: Json->TryGetStringField(TEXT("name"), SavedName) && !SavedName.IsEmpty()))
			{
				OnDone({}, InvalidPresetResponse(bOutfit));
				return;
			}

			if (Action == EMyBondageLifeBodyPresetAction::Apply && bOutfit)
			{
				const TSharedPtr<FJsonObject>* Outfit = nullptr;
				if (!Json->TryGetObjectField(TEXT("outfit"), Outfit) || !Outfit || !Outfit->IsValid()
					|| !ApplyOutfitPresetResponse(**Outfit))
				{
					RefreshOutfits(FString());
					OnDone({}, InvalidPresetResponse(true));
					return;
				}
			}
			else if (Action == EMyBondageLifeBodyPresetAction::Apply)
			{
				const TSharedPtr<FJsonObject>* BodyObject = nullptr;
				FMyBondageLifeBodyProfile Profile;
				if (!Json->TryGetObjectField(TEXT("body"), BodyObject) || !BodyObject || !BodyObject->IsValid()
					|| !ReadBodyProfile(**BodyObject, Profile))
				{
					OnDone({}, InvalidPresetResponse(bOutfit));
					return;
				}
				ApplyBodyPresetProfile(Profile);
			}
			OnDone(SavedName, FText::GetEmpty());
		};

	auto SendRequest = [this, bOutfit, Verb, Path, Body, OnResponse = MoveTemp(OnResponse)]() mutable
	{
		if (bOutfit)
		{
			SendFriendApiRequest(Verb, Path, Body, MoveTemp(OnResponse));
		}
		else
		{
			QueueBodyRequest(Verb, Path, Body, MoveTemp(OnResponse));
		}
	};

	if (bOutfit && Action == EMyBondageLifeBodyPresetAction::Save)
	{
		// 服务端从数据库快照当前穿着，先等刚提交的染色写回，避免预设缺少颜色。
		WhenOutfitColorWritesSettled(MoveTemp(SendRequest));
	}
	else
	{
		SendRequest();
	}
}

bool UMyBondageLifeAccountSubsystem::ApplyOutfitPresetResponse(const FJsonObject& Outfit)
{
	int32 SlotCount = 0;
	FString Owner;
	const TArray<TSharedPtr<FJsonValue>>* Equipped = nullptr;
	if (!Outfit.TryGetStringField(TEXT("account"), Owner) || !Owner.Equals(AccountName, ESearchCase::IgnoreCase)
		|| !ReadInteger(Outfit, TEXT("slotCount"), SlotCount) || SlotCount != FMyBondageLifeOutfitCatalog::SlotCount
		|| !Outfit.TryGetArrayField(TEXT("equipped"), Equipped) || !Equipped)
	{
		return false;
	}

	TMap<int32, FString> Items;
	TMap<int32, TMap<int32, FString>> Colors;
	for (const auto& Entry : *Equipped)
	{
		const TSharedPtr<FJsonObject>* Row = nullptr;
		const TSharedPtr<FJsonObject>* Channels = nullptr;
		int32 Slot = INDEX_NONE;
		FString ItemId;
		if (!Entry || !Entry->TryGetObject(Row) || !Row || !Row->IsValid()
			|| !ReadInteger(**Row, TEXT("slot"), Slot) || Slot < 0 || Slot >= SlotCount || Items.Contains(Slot)
			|| !(*Row)->TryGetStringField(TEXT("itemId"), ItemId) || ItemId.IsEmpty()
			|| !(*Row)->TryGetObjectField(TEXT("colors"), Channels) || !Channels || !Channels->IsValid())
		{
			return false;
		}
		auto& SlotColors = Colors.Add(Slot);
		for (int32 Channel = 1; Channel <= 3; ++Channel)
		{
			const FString Key = FString::FromInt(Channel);
			if ((*Channels)->HasTypedField<EJson::Null>(Key))
			{
				continue;
			}
			FString Hex;
			if (!(*Channels)->TryGetStringField(Key, Hex) || Hex.Len() != 7 || Hex[0] != TCHAR('#'))
			{
				return false;
			}
			for (int32 Index = 1; Index < Hex.Len(); ++Index)
			{
				if (!FChar::IsHexDigit(Hex[Index]))
				{
					return false;
				}
			}
			SlotColors.Add(Channel, MoveTemp(Hex));
		}
		Items.Add(Slot, MoveTemp(ItemId));
	}

	++OwnOutfitSnapshotRevision;
	EquippedOutfits = MoveTemp(Items);
	OwnOutfitColors = MoveTemp(Colors);
	OnOutfitsChanged.Broadcast();

	// 预设响应已经带有完整染色；即使没有实时推送，也立即刷新本地角色外观。
	TArray<FString> Flat;
	Flat.SetNumZeroed(FMyBondageLifeOutfitCatalog::SlotCount * 3);
	for (const TPair<int32, TMap<int32, FString>>& SlotPair : OwnOutfitColors)
	{
		for (int32 Channel = 1; Channel <= 3; ++Channel)
		{
			if (const FString* Hex = SlotPair.Value.Find(Channel))
			{
				const int32 Index = SlotPair.Key * 3 + (Channel - 1);
				if (Flat.IsValidIndex(Index)) { Flat[Index] = *Hex; }
			}
		}
	}
	if (APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr)
	{
		if (AMyBondageLifeCharacter* Char = Cast<AMyBondageLifeCharacter>(PC->GetPawn()))
		{
			Char->SetOutfitColors(Flat);
		}
	}
	return true;
}

FMyBondageLifeBodyProfile UMyBondageLifeAccountSubsystem::GetBodyProfile() const
{
	FMyBondageLifeBodyProfile Profile;
	Profile.HeightScale = HeightScale;
	Profile.HairIndex = HairIndex;
	Profile.SkinId = SkinId;
	Profile.SkinColorIndex = SkinColorIndex;
	Profile.MakeupIndex = MakeupIndex;
	Profile.EyeIndex = EyeIndex;
	Profile.BreastIndex = BreastIndex;
	Profile.WaistIndex = WaistIndex;
	Profile.ThighIndex = ThighIndex;
	Profile.ButtIndex = ButtIndex;
	Profile.ShoulderIndex = ShoulderIndex;
	Profile.IdlePose = IdlePose;
	Profile.WalkPose = WalkPose;
	return Profile;
}

void UMyBondageLifeAccountSubsystem::ApplyBodyPresetProfile(const FMyBondageLifeBodyProfile& Profile)
{
	HeightScale = Profile.HeightScale;
	HairIndex = Profile.HairIndex;
	SkinId = Profile.SkinId;
	SkinColorIndex = Profile.SkinColorIndex;
	MakeupIndex = Profile.MakeupIndex;
	EyeIndex = Profile.EyeIndex;
	BreastIndex = Profile.BreastIndex;
	WaistIndex = Profile.WaistIndex;
	ThighIndex = Profile.ThighIndex;
	ButtIndex = Profile.ButtIndex;
	ShoulderIndex = Profile.ShoulderIndex;
	IdlePose = Profile.IdlePose;
	WalkPose = Profile.WalkPose;
	UnsavedBodyFields.Reset();
	UserProfiles.Remove(AccountName);
	UserProfileFetchSeconds.Remove(AccountName);

	if (APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController())
	{
		if (AMyBondageLifeCharacter* Character = Cast<AMyBondageLifeCharacter>(PC->GetPawn()))
		{
			Character->ApplyBodyPreset(Profile);
		}
	}
	OnBodyPresetApplied.Broadcast();
}
