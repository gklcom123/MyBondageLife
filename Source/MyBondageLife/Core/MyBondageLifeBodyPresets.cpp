// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeAccountSubsystem.h"

#include "Containers/StringConv.h"
#include "Dom/JsonObject.h"
#include "MyBondageLifeCharacter.h"
#include "GameFramework/PlayerController.h"

namespace
{
	constexpr const TCHAR* PresetsPath = TEXT("/users/me/body-presets");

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
			&& ReadInteger(Json, TEXT("shoulderIndex"), Out.ShoulderIndex)
			&& ReadInteger(Json, TEXT("idlePose"), Out.IdlePose)
			&& ReadInteger(Json, TEXT("walkPose"), Out.WalkPose)
			&& Out.IsValid();
	}

	FText GetPresetError(int32 Status, const TSharedPtr<FJsonObject>& Json)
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
		if (Status == 401)
		{
			return FText::FromString(TEXT("登录已失效，请重新登录。"));
		}
		return FText::FromString(TEXT("身体预设操作失败，请重试。"));
	}

	FText InvalidPresetResponse()
	{
		return FText::FromString(TEXT("无法读取服务端返回的身体预设数据。"));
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

void UMyBondageLifeAccountSubsystem::ListBodyPresets(
	TFunction<void(const TArray<FString>&, const FText&)> OnDone)
{
	QueueBodyRequest(TEXT("GET"), PresetsPath, nullptr,
		[OnDone = MoveTemp(OnDone)](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			const TArray<TSharedPtr<FJsonValue>>* Slots = nullptr;
			if (!bOk || !Json || !Json->TryGetArrayField(TEXT("slots"), Slots) || Slots->Num() != BodyPresetSlotCount)
			{
				OnDone({}, bOk ? InvalidPresetResponse() : GetPresetError(Status, Json));
				return;
			}

			TArray<FString> Names;
			Names.SetNum(BodyPresetSlotCount);
			TSet<int32> SeenSlots;
			for (const TSharedPtr<FJsonValue>& Entry : *Slots)
			{
				const TSharedPtr<FJsonObject>* Row = nullptr;
				int32 Slot = INDEX_NONE;
				if (!Entry || !Entry->TryGetObject(Row) || !Row || !Row->IsValid()
					|| !ReadInteger(**Row, TEXT("slot"), Slot) || !Names.IsValidIndex(Slot) || SeenSlots.Contains(Slot))
				{
					OnDone({}, InvalidPresetResponse());
					return;
				}
				if (!(*Row)->HasTypedField<EJson::Null>(TEXT("name")) && !(*Row)->TryGetStringField(TEXT("name"), Names[Slot]))
				{
					OnDone({}, InvalidPresetResponse());
					return;
				}
				SeenSlots.Add(Slot);
			}
			OnDone(Names, FText::GetEmpty());
		});
}

void UMyBondageLifeAccountSubsystem::ChangeBodyPreset(EMyBondageLifeBodyPresetAction Action, int32 Slot,
	const FString& Name, TFunction<void(const FString&, const FText&)> OnDone)
{
	if (Slot < 0 || Slot >= BodyPresetSlotCount)
	{
		OnDone({}, InvalidPresetResponse());
		return;
	}

	FString Verb;
	FString Path = FString::Printf(TEXT("%s/%d"), PresetsPath, Slot);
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
		Verb = TEXT("POST");
		Path += TEXT("/apply");
		break;
	case EMyBondageLifeBodyPresetAction::Clear:
		Verb = TEXT("DELETE");
		break;
	}

	QueueBodyRequest(Verb, Path, Body,
		[this, Action, Slot, OnDone = MoveTemp(OnDone)](bool bOk, int32 Status, const TSharedPtr<FJsonObject>& Json)
		{
			if (!bOk)
			{
				OnDone({}, GetPresetError(Status, Json));
				return;
			}

			int32 ReturnedSlot = INDEX_NONE;
			FString SavedName;
			const bool bClear = Action == EMyBondageLifeBodyPresetAction::Clear;
			if (!Json || !ReadInteger(*Json, TEXT("slot"), ReturnedSlot) || ReturnedSlot != Slot
				|| !(bClear ? Json->HasTypedField<EJson::Null>(TEXT("name"))
					: Json->TryGetStringField(TEXT("name"), SavedName) && !SavedName.IsEmpty()))
			{
				OnDone({}, InvalidPresetResponse());
				return;
			}

			if (Action == EMyBondageLifeBodyPresetAction::Apply)
			{
				const TSharedPtr<FJsonObject>* BodyObject = nullptr;
				FMyBondageLifeBodyProfile Profile;
				if (!Json->TryGetObjectField(TEXT("body"), BodyObject) || !BodyObject || !BodyObject->IsValid()
					|| !ReadBodyProfile(**BodyObject, Profile))
				{
					OnDone({}, InvalidPresetResponse());
					return;
				}
				ApplyBodyPresetProfile(Profile);
			}
			OnDone(SavedName, FText::GetEmpty());
		});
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
