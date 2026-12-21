// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Core/MyBondageLifeRestraintCatalog.h"

#include "MyBondageLife.h"

/**
 *  Cross-account wardrobe access.
 *
 *  The permission rules mirror docs/FriendWardrobeAPI.md:
 *    - any friend can *view* another wardrobe (handled by the UI),
 *    - equipping/removing requires actor class 1 or 2 and target class 2..4,
 *    - locking has its own rules, enforced by the server.
 */
int32 UMyBondageLifeAccountSubsystem::GetFriendClass(const FString& InAccountName) const
{
	for (const FMyBondageLifeFriendEntry& Entry : Friends)
	{
		if (Entry.AccountName.Equals(InAccountName, ESearchCase::IgnoreCase))
		{
			return Entry.CharacterClass;
		}
	}

	if (const FMyBondageLifeUserProfile* Profile = UserProfiles.Find(InAccountName))
	{
		return Profile->CharacterClass;
	}

	// Not a friend (or not loaded yet): unknown.
	return 0;
}

bool UMyBondageLifeAccountSubsystem::CanEditRestraintsOf(const FString& InAccountName) const
{
	if (InAccountName.IsEmpty() || InAccountName.Equals(AccountName, ESearchCase::IgnoreCase))
	{
		return true;
	}

	const int32 ActorClass = GetCharacterClass();
	int32 OwnerClass = GetFriendClass(InAccountName);
	if (!IsFriend(InAccountName))
	{
		// 非好友：只有目标开启 allowAllBondage 时才允许，且职业规则保持不变。
		FMyBondageLifeUserProfile Profile;
		if (!GetUserProfile(InAccountName, Profile) || !Profile.bAllowAllBondage)
		{
			return false;
		}
		OwnerClass = Profile.CharacterClass;
	}

	// Only dominants and switches may configure other people.
	if (ActorClass != 1 && ActorClass != 2)
	{
		return false;
	}

	// Targets must be switch / submissive / slave.
	return OwnerClass >= 2 && OwnerClass <= 4;
}

void UMyBondageLifeAccountSubsystem::RefreshRestraintsFor(const FString& InAccountName)
{
	const FString Target = InAccountName.IsEmpty() ? AccountName : InAccountName;
	if (!ViewedAccount.Equals(Target, ESearchCase::IgnoreCase))
	{
		ViewedAccount = Target;
		ViewedRestraints.Reset();
		ViewedLocks.Reset();
		ViewedRestraintGears.Reset();
		bHasViewedRestraints = false;
		ViewedRestraintsAppliedRequest = ViewedRestraintsRequest;
	}
	const uint64 Request = ++ViewedRestraintsRequest;

	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);

	SendFriendApiRequest(TEXT("GET"), FString::Printf(TEXT("/users/%s/restraints"), *Target), nullptr,
		[WeakThis, Target, Request](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self || !bOk || !Json.IsValid()
				|| !Self->ViewedAccount.Equals(Target, ESearchCase::IgnoreCase)
				|| Request <= Self->ViewedRestraintsAppliedRequest)
			{
				return;
			}

			const TArray<TSharedPtr<FJsonValue>>* Equipped = nullptr;
			if (!Json->TryGetArrayField(TEXT("equipped"), Equipped) || !Equipped)
			{
				return;
			}

			Self->ViewedRestraintsAppliedRequest = Request;
			Self->bHasViewedRestraints = true;
			Self->ViewedRestraints.Reset();
			Self->ViewedLocks.Reset();
			Self->ViewedRestraintGears.Reset();

			for (const TSharedPtr<FJsonValue>& Value : *Equipped)
			{
				const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
				if (!Item.IsValid())
				{
					continue;
				}

				double SlotValue = 0.0;
				FString ItemId;
				if (!Item->TryGetNumberField(TEXT("slot"), SlotValue) || !Item->TryGetStringField(TEXT("itemId"), ItemId))
				{
					continue;
				}

				const int32 SlotIndex = FMath::Clamp(static_cast<int32>(SlotValue), 0, FMyBondageLifeRestraintCatalog::SlotCount - 1);
				Self->ViewedRestraints.Add(SlotIndex, ItemId);
				double GearValue = 1.0;
				Item->TryGetNumberField(TEXT("gear"), GearValue);
				Self->ViewedRestraintGears.Add(SlotIndex, FMath::Clamp(static_cast<int32>(GearValue), 1, 3));

				const TSharedPtr<FJsonObject>* LockObject = nullptr;
				if (!Item->TryGetObjectField(TEXT("lock"), LockObject) || !LockObject || !LockObject->IsValid())
				{
					continue;
				}

				FMyBondageLifeRestraintLock Lock;
				double LockType = 0.0;
				LockObject->Get()->TryGetNumberField(TEXT("lockType"), LockType);
				Lock.LockType = static_cast<int32>(LockType);
				LockObject->Get()->TryGetStringField(TEXT("lockedBy"), Lock.LockedBy);
				LockObject->Get()->TryGetStringField(TEXT("lockedByName"), Lock.LockedByName);
				LockObject->Get()->TryGetBoolField(TEXT("canUnlock"), Lock.bCanUnlock);
				LockObject->Get()->TryGetStringField(TEXT("unlockReason"), Lock.UnlockReason);

				FString ExpiresAt;
				if (LockObject->Get()->TryGetStringField(TEXT("expiresAt"), ExpiresAt) && !ExpiresAt.IsEmpty())
				{
					Lock.bHasExpiry = FDateTime::ParseIso8601(*ExpiresAt, Lock.ExpiresAt);
				}

				if (Lock.LockType > 0)
				{
					Self->ViewedLocks.Add(SlotIndex, Lock);
				}
			}

			UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: view %s -> %d slot(s)."), *Target, Self->ViewedRestraints.Num());
			Self->OnRestraintsChanged.Broadcast();
		});
}

FString UMyBondageLifeAccountSubsystem::GetViewedRestraint(int32 Slot) const
{
	if (const FString* Found = ViewedRestraints.Find(Slot))
	{
		return *Found;
	}
	return FString();
}

FMyBondageLifeRestraintLock UMyBondageLifeAccountSubsystem::GetViewedLock(int32 Slot) const
{
	if (const FMyBondageLifeRestraintLock* Found = ViewedLocks.Find(Slot))
	{
		return *Found;
	}
	return FMyBondageLifeRestraintLock();
}

int32 UMyBondageLifeAccountSubsystem::GetViewedRestraintGear(int32 Slot) const
{
	if (const int32* Found = ViewedRestraintGears.Find(Slot))
	{
		return FMath::Clamp(*Found, 1, 3);
	}
	return 1;
}

void UMyBondageLifeAccountSubsystem::SetRestraintGearFor(const FString& InAccountName, int32 Slot, int32 Gear)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount)
	{
		return;
	}

	const bool bOwn = InAccountName.IsEmpty() || InAccountName.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : InAccountName;
	const bool bWorn = bOwn ? EquippedRestraints.Contains(Slot) : ViewedRestraints.Contains(Slot);
	if (!bWorn)
	{
		return;
	}

	const int32 PreviousGear = bOwn ? GetEquippedRestraintGear(Slot) : GetViewedRestraintGear(Slot);
	const int32 NewGear = FMath::Clamp(Gear, 1, 3);
	if (bOwn)
	{
		EquippedRestraintGears.Add(Slot, NewGear);
	}
	else
	{
		ViewedRestraintGears.Add(Slot, NewGear);
	}
	OnRestraintsChanged.Broadcast();

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("gear"), NewGear);
	const FString Path = FString::Printf(TEXT("/users/%s/restraints/%d/gear"), *Target, Slot);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("PUT"), Path, Body,
		[WeakThis, Target, Slot, NewGear, PreviousGear, bOwn](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			if (bOk)
			{
				double ReturnedGear = 0.0;
				if (Json && Json->TryGetNumberField(TEXT("gear"), ReturnedGear))
				{
					const int32 ConfirmedGear = FMath::Clamp(static_cast<int32>(ReturnedGear), 1, 3);
					if (bOwn) { Self->EquippedRestraintGears.Add(Slot, ConfirmedGear); }
					else { Self->ViewedRestraintGears.Add(Slot, ConfirmedGear); }
				}
				// 服务端已更新，下一次实时事件/同步会带回完整权威数据。
				return;
			}

			UE_LOG(LogMyBondageLife, Warning, TEXT("Restraint gear: save failed %s slot=%d gear=%d (%d)."),
				*Target, Slot, NewGear, StatusCode);
			if (bOwn)
			{
				if (Self->GetEquippedRestraintGear(Slot) == NewGear)
				{
					Self->EquippedRestraintGears.Add(Slot, PreviousGear);
				}
			}
			else if (Self->GetViewedRestraintGear(Slot) == NewGear)
			{
				Self->ViewedRestraintGears.Add(Slot, PreviousGear);
			}
			Self->OnRestraintsChanged.Broadcast();
		});
}

void UMyBondageLifeAccountSubsystem::EquipRestraintFor(const FString& InAccountName, int32 Slot, const FString& ItemId)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount || ItemId.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("itemId"), ItemId);

	const FString Path = FString::Printf(TEXT("/users/%s/restraints/%d"), *InAccountName, Slot);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString Target = InAccountName;

	SendFriendApiRequest(TEXT("PUT"), Path, Body,
		[WeakThis, Target, ItemId](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			if (bOk)
			{
				Self->AnnounceRestraintChange(Target, ItemId, true);
			}
			else
			{
				Self->HandleWardrobeOwnershipRejected(false, FString(), StatusCode, Json);
			}
			UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: equip on %s %s (%d)."),
				*Target, bOk ? TEXT("ok") : TEXT("failed"), StatusCode);
			if (Self->ViewedAccount.Equals(Target, ESearchCase::IgnoreCase))
			{
				Self->RefreshRestraintsFor(Target);
			}
		});
}

void UMyBondageLifeAccountSubsystem::UnequipRestraintFor(const FString& InAccountName, int32 Slot)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount)
	{
		return;
	}

	const FString Path = FString::Printf(TEXT("/users/%s/restraints/%d"), *InAccountName, Slot);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString Target = InAccountName;

	const FString RemovedItemId = ViewedAccount.Equals(Target, ESearchCase::IgnoreCase) ? GetViewedRestraint(Slot) : FString();
	SendFriendApiRequest(TEXT("DELETE"), Path, MakeShared<FJsonObject>(),
		[WeakThis, Target, RemovedItemId](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			if (bOk)
			{
				FString ConfirmedItemId = RemovedItemId;
				if (Json && Json->HasField(TEXT("removedItemId")))
				{
					ConfirmedItemId.Reset();
					Json->TryGetStringField(TEXT("removedItemId"), ConfirmedItemId);
				}
				Self->AnnounceRestraintChange(Target, ConfirmedItemId, false);
			}
			UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: unequip on %s %s (%d)."),
				*Target, bOk ? TEXT("ok") : TEXT("failed"), StatusCode);
			if (Self->ViewedAccount.Equals(Target, ESearchCase::IgnoreCase))
			{
				Self->RefreshRestraintsFor(Target);
			}
		});
}

void UMyBondageLifeAccountSubsystem::LockRestraintFor(const FString& InAccountName, int32 Slot, int32 LockType, int32 DurationSeconds, const FString& Password)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount || LockType < 1 || LockType > 6)
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("lockType"), LockType);
	if (DurationSeconds > 0)
	{
		Body->SetNumberField(TEXT("durationSeconds"), DurationSeconds);
	}
	if (!Password.IsEmpty())
	{
		Body->SetStringField(TEXT("password"), Password);
	}

	const FString Path = FString::Printf(TEXT("/users/%s/restraints/%d/lock"), *InAccountName, Slot);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString Target = InAccountName;
	const FString LockedItemId = GetViewedRestraint(Slot);

	SendFriendApiRequest(TEXT("POST"), Path, Body,
		[WeakThis, Target, Slot, LockType, LockedItemId](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: lock on %s %s (%d)."),
				*Target, bOk ? TEXT("ok") : TEXT("failed"), StatusCode);
			if (bOk)
			{
				Self->AnnounceLockChange(Target, Slot, LockType, LockedItemId);
			}
			if (Self->ViewedAccount.Equals(Target, ESearchCase::IgnoreCase))
			{
				Self->RefreshRestraintsFor(Target);
			}
		});
}

void UMyBondageLifeAccountSubsystem::UnlockRestraintFor(const FString& InAccountName, int32 Slot, const FString& Password)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount)
	{
		return;
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	if (!Password.IsEmpty())
	{
		Body->SetStringField(TEXT("password"), Password);
	}

	const FString Path = FString::Printf(TEXT("/users/%s/restraints/%d/lock"), *InAccountName, Slot);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	const FString Target = InAccountName;

	SendFriendApiRequest(TEXT("DELETE"), Path, Body,
		[WeakThis, Target](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: unlock on %s %s (%d)."),
				*Target, bOk ? TEXT("ok") : TEXT("failed"), StatusCode);
			if (Self->ViewedAccount.Equals(Target, ESearchCase::IgnoreCase))
			{
				Self->RefreshRestraintsFor(Target);
			}
		});
}

FString UMyBondageLifeAccountSubsystem::FindAccountByCharacterName(const FText& InCharacterName) const
{
	const FString Wanted = InCharacterName.ToString();
	for (const FMyBondageLifeFriendEntry& Entry : Friends)
	{
		if (Entry.CharacterName.Equals(Wanted, ESearchCase::IgnoreCase))
		{
			return Entry.AccountName;
		}
	}
	return FString();
}
