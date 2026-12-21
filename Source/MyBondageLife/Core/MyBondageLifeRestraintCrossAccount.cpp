// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Core/MyBondageLifeRestraintCatalog.h"

#include "MyBondageLife.h"

namespace
{
	bool SameRemoteEntries(const TArray<FMyBondageLifeRemoteRestraintEntry>& A,
		const TArray<FMyBondageLifeRemoteRestraintEntry>& B)
	{
		if (A.Num() != B.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			const FMyBondageLifeRemoteRestraintEntry& L = A[Index];
			const FMyBondageLifeRemoteRestraintEntry& R = B[Index];
			if (L.Slot != R.Slot || L.ItemId != R.ItemId || L.Gear != R.Gear
				|| L.AllowGroup != R.AllowGroup || L.bCanControlGear != R.bCanControlGear
				|| L.bCanChangeAllowGroup != R.bCanChangeAllowGroup
				|| L.AllowGroupMin != R.AllowGroupMin || L.AllowGroupMax != R.AllowGroupMax
				|| L.bIsOn != R.bIsOn)
			{
				return false;
			}
		}
		return true;
	}
}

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
		ViewedRestraintAllowGroups.Reset();
		ViewedRestraintOnStates.Reset();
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
			Self->ViewedRestraintAllowGroups.Reset();
			Self->ViewedRestraintOnStates.Reset();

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
				double AllowGroupValue = 1.0;
				Item->TryGetNumberField(TEXT("allowGroup"), AllowGroupValue);
				Self->ViewedRestraintAllowGroups.Add(SlotIndex, FMath::Clamp(static_cast<int32>(AllowGroupValue), 1, 4));
				bool bIsOn = true;
				Item->TryGetBoolField(TEXT("isOn"), bIsOn);
				Self->ViewedRestraintOnStates.Add(SlotIndex, bIsOn);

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

int32 UMyBondageLifeAccountSubsystem::GetViewedRestraintAllowGroup(int32 Slot) const
{
	if (const int32* Found = ViewedRestraintAllowGroups.Find(Slot))
	{
		return FMath::Clamp(*Found, 1, 4);
	}
	return 1;
}

bool UMyBondageLifeAccountSubsystem::GetViewedRestraintIsOn(int32 Slot) const
{
	if (const bool* Found = ViewedRestraintOnStates.Find(Slot))
	{
		return *Found;
	}
	return true;
}

FMyBondageLifeRemoteRestraintEntry* UMyBondageLifeAccountSubsystem::FindRemoteRestraintEntry(const FString& InAccountName, int32 Slot)
{
	TArray<FMyBondageLifeRemoteRestraintEntry>* Entries = RemoteRestraints.Find(InAccountName);
	if (!Entries)
	{
		return nullptr;
	}
	for (FMyBondageLifeRemoteRestraintEntry& Entry : *Entries)
	{
		if (Entry.Slot == Slot)
		{
			return &Entry;
		}
	}
	return nullptr;
}

void UMyBondageLifeAccountSubsystem::RefreshRemoteEntryControlFlag(FMyBondageLifeRemoteRestraintEntry& Entry)
{
	// allowGroupMin encodes the viewer's relation: 1 = master, 2 = lover, 3 = friend, 4 = other.
	Entry.bCanControlGear = Entry.AllowGroupMin <= Entry.AllowGroup;
}

TArray<FMyBondageLifeRemoteRestraintEntry> UMyBondageLifeAccountSubsystem::GetRemoteRestraintsFor(const FString& InAccountName) const
{
	if (const TArray<FMyBondageLifeRemoteRestraintEntry>* Found = RemoteRestraints.Find(InAccountName))
	{
		return *Found;
	}
	return TArray<FMyBondageLifeRemoteRestraintEntry>();
}

bool UMyBondageLifeAccountSubsystem::HasRemoteRestraintsFor(const FString& InAccountName) const
{
	return RemoteRestraints.Contains(InAccountName);
}

void UMyBondageLifeAccountSubsystem::RefreshRemoteRestraintsFor(const TArray<FString>& InAccountNames)
{
	for (const FString& RawAccount : InAccountNames)
	{
		const FString Target = RawAccount.TrimStartAndEnd();
		if (Target.IsEmpty() || Target.Equals(AccountName, ESearchCase::IgnoreCase))
		{
			continue;
		}
		if (RemoteRestraintsInFlight.Contains(Target))
		{
			continue;
		}

		RemoteRestraintsInFlight.Add(Target);
		const uint64 Request = ++RemoteRestraintsRequests.FindOrAdd(Target);
		TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
		SendFriendApiRequest(TEXT("GET"), FString::Printf(TEXT("/users/%s/restraints"), *Target), nullptr,
			[WeakThis, Target, Request](bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
			{
				UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
				if (!Self)
				{
					return;
				}
				Self->RemoteRestraintsInFlight.Remove(Target);
				if (!bOk || !Json.IsValid())
				{
					return;
				}
				if (Request <= Self->RemoteRestraintsAppliedRequest.FindRef(Target))
				{
					return;
				}

				const TArray<TSharedPtr<FJsonValue>>* Equipped = nullptr;
				if (!Json->TryGetArrayField(TEXT("equipped"), Equipped) || !Equipped)
				{
					return;
				}

				TArray<FMyBondageLifeRemoteRestraintEntry> Entries;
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

					FMyBondageLifeRemoteRestraintEntry Entry;
					Entry.Slot = FMath::Clamp(static_cast<int32>(SlotValue), 0, FMyBondageLifeRestraintCatalog::SlotCount - 1);
					Entry.ItemId = ItemId;
					double GearValue = 1.0;
					Item->TryGetNumberField(TEXT("gear"), GearValue);
					Entry.Gear = FMath::Clamp(static_cast<int32>(GearValue), 1, 3);
					double AllowGroupValue = 1.0;
					Item->TryGetNumberField(TEXT("allowGroup"), AllowGroupValue);
					Entry.AllowGroup = FMath::Clamp(static_cast<int32>(AllowGroupValue), 1, 4);
					bool bIsOn = true;
					Item->TryGetBoolField(TEXT("isOn"), bIsOn);
					Entry.bIsOn = bIsOn;

					const TSharedPtr<FJsonObject>* RemoteObject = nullptr;
					if (Item->TryGetObjectField(TEXT("remote"), RemoteObject) && RemoteObject && RemoteObject->IsValid())
					{
						RemoteObject->Get()->TryGetBoolField(TEXT("canControlGear"), Entry.bCanControlGear);
						RemoteObject->Get()->TryGetBoolField(TEXT("canChangeAllowGroup"), Entry.bCanChangeAllowGroup);
						double MinValue = 4.0;
						double MaxValue = 4.0;
						if (RemoteObject->Get()->TryGetNumberField(TEXT("allowGroupMin"), MinValue))
						{
							Entry.AllowGroupMin = FMath::Clamp(static_cast<int32>(MinValue), 1, 4);
						}
						if (RemoteObject->Get()->TryGetNumberField(TEXT("allowGroupMax"), MaxValue))
						{
							Entry.AllowGroupMax = FMath::Clamp(static_cast<int32>(MaxValue), Entry.AllowGroupMin, 4);
						}
					}
					if (Entry.AllowGroupMin > Entry.AllowGroupMax)
					{
						Entry.AllowGroupMax = Entry.AllowGroupMin;
					}
					Entries.Add(MoveTemp(Entry));
				}

				Self->RemoteRestraintsAppliedRequest.Add(Target, Request);
				const TArray<FMyBondageLifeRemoteRestraintEntry>* Existing = Self->RemoteRestraints.Find(Target);
				const bool bChanged = !Existing || !SameRemoteEntries(*Existing, Entries);
				Self->RemoteRestraints.Add(Target, MoveTemp(Entries));
				if (bChanged)
				{
					UE_LOG(LogMyBondageLife, Log, TEXT("Remote: %s -> %d slot(s) changed."), *Target,
						Self->RemoteRestraints.FindRef(Target).Num());
					Self->OnRemoteRestraintsChanged.Broadcast(Target);
				}
			});
	}
}

void UMyBondageLifeAccountSubsystem::SetRestraintGearFor(const FString& InAccountName, int32 Slot, int32 Gear, const FString& TargetDisplayName)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount)
	{
		return;
	}

	const bool bOwn = InAccountName.IsEmpty() || InAccountName.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : InAccountName;
	FString ItemId;
	int32 PreviousGear = 1;
	if (bOwn)
	{
		if (!EquippedRestraints.Contains(Slot))
		{
			return;
		}
		ItemId = GetEquippedRestraint(Slot);
		PreviousGear = GetEquippedRestraintGear(Slot);
		if (!GetEquippedRestraintIsOn(Slot))
		{
			return;
		}
	}
	else
	{
		if (const FMyBondageLifeRemoteRestraintEntry* RemoteEntry = FindRemoteRestraintEntry(InAccountName, Slot))
		{
			ItemId = RemoteEntry->ItemId;
			PreviousGear = RemoteEntry->Gear;
		}
		if (ItemId.IsEmpty() && ViewedAccount.Equals(InAccountName, ESearchCase::IgnoreCase))
		{
			if (const FString* ViewedItem = ViewedRestraints.Find(Slot))
			{
				ItemId = *ViewedItem;
				PreviousGear = GetViewedRestraintGear(Slot);
			}
		}
		if (ItemId.IsEmpty())
		{
			return;
		}

		// A powered-off restraint cannot change gear until it is switched on again.
		bool bIsOn = true;
		if (const FMyBondageLifeRemoteRestraintEntry* OnEntry = FindRemoteRestraintEntry(InAccountName, Slot))
		{
			bIsOn = OnEntry->bIsOn;
		}
		else if (ViewedAccount.Equals(InAccountName, ESearchCase::IgnoreCase))
		{
			bIsOn = GetViewedRestraintIsOn(Slot);
		}
		if (!bIsOn)
		{
			return;
		}
	}

	const int32 NewGear = FMath::Clamp(Gear, 1, 3);
	const bool bViewedTarget = !bOwn && ViewedAccount.Equals(InAccountName, ESearchCase::IgnoreCase);
	if (bOwn)
	{
		EquippedRestraintGears.Add(Slot, NewGear);
	}
	else
	{
		if (FMyBondageLifeRemoteRestraintEntry* RemoteEntry = FindRemoteRestraintEntry(InAccountName, Slot))
		{
			RemoteEntry->Gear = NewGear;
		}
		if (bViewedTarget)
		{
			ViewedRestraintGears.Add(Slot, NewGear);
		}
	}
	if (bOwn || bViewedTarget)
	{
		OnRestraintsChanged.Broadcast();
	}
	if (!bOwn)
	{
		OnRemoteRestraintsChanged.Broadcast(InAccountName);
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("gear"), NewGear);
	const FString Path = FString::Printf(TEXT("/users/%s/restraints/%d/gear"), *Target, Slot);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("PUT"), Path, Body,
		[WeakThis, Target, InAccountName, Slot, NewGear, PreviousGear, bOwn, bViewedTarget, ItemId, TargetDisplayName]
		(bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			if (bOk)
			{
				int32 ConfirmedGear = NewGear;
				double ReturnedGear = 0.0;
				if (Json && Json->TryGetNumberField(TEXT("gear"), ReturnedGear))
				{
					ConfirmedGear = FMath::Clamp(static_cast<int32>(ReturnedGear), 1, 3);
				}
				if (bOwn)
				{
					Self->EquippedRestraintGears.Add(Slot, ConfirmedGear);
				}
				else
				{
					if (FMyBondageLifeRemoteRestraintEntry* RemoteEntry = Self->FindRemoteRestraintEntry(InAccountName, Slot))
					{
						RemoteEntry->Gear = ConfirmedGear;
						double ReturnedAllowGroup = 0.0;
						if (Json && Json->TryGetNumberField(TEXT("allowGroup"), ReturnedAllowGroup))
						{
							RemoteEntry->AllowGroup = FMath::Clamp(static_cast<int32>(ReturnedAllowGroup), 1, 4);
							Self->RefreshRemoteEntryControlFlag(*RemoteEntry);
						}
					}
					if (bViewedTarget)
					{
						Self->ViewedRestraintGears.Add(Slot, ConfirmedGear);
						double ReturnedAllowGroup = 0.0;
						if (Json && Json->TryGetNumberField(TEXT("allowGroup"), ReturnedAllowGroup))
						{
							Self->ViewedRestraintAllowGroups.Add(Slot, FMath::Clamp(static_cast<int32>(ReturnedAllowGroup), 1, 4));
						}
					}
				}
				if (bOwn || bViewedTarget)
				{
					Self->OnRestraintsChanged.Broadcast();
				}
				if (!bOwn)
				{
					Self->OnRemoteRestraintsChanged.Broadcast(InAccountName);
				}
				Self->AnnounceGearChange(bOwn ? FString() : InAccountName, ItemId, ConfirmedGear, TargetDisplayName);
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
			else
			{
				if (FMyBondageLifeRemoteRestraintEntry* RemoteEntry = Self->FindRemoteRestraintEntry(InAccountName, Slot))
				{
					if (RemoteEntry->Gear == NewGear)
					{
						RemoteEntry->Gear = PreviousGear;
					}
				}
				if (bViewedTarget && Self->GetViewedRestraintGear(Slot) == NewGear)
				{
					Self->ViewedRestraintGears.Add(Slot, PreviousGear);
				}
			}
			if (bOwn || bViewedTarget)
			{
				Self->OnRestraintsChanged.Broadcast();
			}
			if (!bOwn)
			{
				Self->OnRemoteRestraintsChanged.Broadcast(InAccountName);
			}
		});
}

void UMyBondageLifeAccountSubsystem::SetRestraintAllowGroupFor(const FString& InAccountName, int32 Slot, int32 AllowGroup)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount)
	{
		return;
	}

	const bool bOwn = InAccountName.IsEmpty() || InAccountName.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : InAccountName;
	const int32 NewGroup = FMath::Clamp(AllowGroup, 1, 4);
	const bool bViewedTarget = !bOwn && ViewedAccount.Equals(InAccountName, ESearchCase::IgnoreCase);
	int32 PreviousGroup = 1;
	if (bOwn)
	{
		if (!EquippedRestraints.Contains(Slot))
		{
			return;
		}
		if (!GetEquippedRestraintIsOn(Slot))
		{
			return;
		}
		PreviousGroup = GetEquippedRestraintAllowGroup(Slot);
		EquippedRestraintAllowGroups.Add(Slot, NewGroup);
		OnRestraintsChanged.Broadcast();
	}
	else
	{
		FMyBondageLifeRemoteRestraintEntry* RemoteEntry = FindRemoteRestraintEntry(InAccountName, Slot);
		const bool bViewedSlot = bViewedTarget && ViewedRestraints.Contains(Slot);
		if (!RemoteEntry && !bViewedSlot)
		{
			return;
		}
		bool bIsOn = true;
		if (RemoteEntry)
		{
			bIsOn = RemoteEntry->bIsOn;
		}
		else if (const bool* OnValue = ViewedRestraintOnStates.Find(Slot))
		{
			bIsOn = *OnValue;
		}
		if (!bIsOn)
		{
			return;
		}
		if (RemoteEntry)
		{
			PreviousGroup = RemoteEntry->AllowGroup;
			RemoteEntry->AllowGroup = NewGroup;
			RefreshRemoteEntryControlFlag(*RemoteEntry);
		}
		if (bViewedSlot)
		{
			if (!RemoteEntry)
			{
				PreviousGroup = GetViewedRestraintAllowGroup(Slot);
			}
			ViewedRestraintAllowGroups.Add(Slot, NewGroup);
			OnRestraintsChanged.Broadcast();
		}
		OnRemoteRestraintsChanged.Broadcast(InAccountName);
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("allowGroup"), NewGroup);
	const FString Path = FString::Printf(TEXT("/users/%s/restraints/%d/allow-group"), *Target, Slot);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("PUT"), Path, Body,
		[WeakThis, Target, InAccountName, Slot, NewGroup, PreviousGroup, bOwn, bViewedTarget]
		(bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			if (bOk)
			{
				int32 ConfirmedGroup = NewGroup;
				double ReturnedGroup = 0.0;
				if (Json && Json->TryGetNumberField(TEXT("allowGroup"), ReturnedGroup))
				{
					ConfirmedGroup = FMath::Clamp(static_cast<int32>(ReturnedGroup), 1, 4);
				}
				if (bOwn)
				{
					Self->EquippedRestraintAllowGroups.Add(Slot, ConfirmedGroup);
				}
				else
				{
					if (FMyBondageLifeRemoteRestraintEntry* RemoteEntry = Self->FindRemoteRestraintEntry(InAccountName, Slot))
					{
						RemoteEntry->AllowGroup = ConfirmedGroup;
						Self->RefreshRemoteEntryControlFlag(*RemoteEntry);
					}
					if (bViewedTarget)
					{
						Self->ViewedRestraintAllowGroups.Add(Slot, ConfirmedGroup);
					}
				}
				if (bOwn || bViewedTarget)
				{
					Self->OnRestraintsChanged.Broadcast();
				}
				if (!bOwn)
				{
					Self->OnRemoteRestraintsChanged.Broadcast(InAccountName);
				}
				return;
			}

			UE_LOG(LogMyBondageLife, Warning, TEXT("Restraint allow-group: save failed %s slot=%d group=%d (%d)."),
				*Target, Slot, NewGroup, StatusCode);
			if (bOwn)
			{
				if (Self->GetEquippedRestraintAllowGroup(Slot) == NewGroup)
				{
					Self->EquippedRestraintAllowGroups.Add(Slot, PreviousGroup);
				}
				Self->OnRestraintsChanged.Broadcast();
			}
			else
			{
				if (FMyBondageLifeRemoteRestraintEntry* RemoteEntry = Self->FindRemoteRestraintEntry(InAccountName, Slot))
				{
					if (RemoteEntry->AllowGroup == NewGroup)
					{
						RemoteEntry->AllowGroup = PreviousGroup;
						Self->RefreshRemoteEntryControlFlag(*RemoteEntry);
					}
				}
				if (bViewedTarget && Self->GetViewedRestraintAllowGroup(Slot) == NewGroup)
				{
					Self->ViewedRestraintAllowGroups.Add(Slot, PreviousGroup);
				}
				if (bViewedTarget)
				{
					Self->OnRestraintsChanged.Broadcast();
				}
				Self->OnRemoteRestraintsChanged.Broadcast(InAccountName);
			}
		});
}

void UMyBondageLifeAccountSubsystem::SetRestraintPowerFor(const FString& InAccountName, int32 Slot, bool bIsOn, const FString& TargetDisplayName)
{
	if (Slot < 0 || Slot >= FMyBondageLifeRestraintCatalog::SlotCount)
	{
		return;
	}

	const bool bOwn = InAccountName.IsEmpty() || InAccountName.Equals(AccountName, ESearchCase::IgnoreCase);
	const FString Target = bOwn ? FString(TEXT("me")) : InAccountName;
	const bool bViewedTarget = !bOwn && ViewedAccount.Equals(InAccountName, ESearchCase::IgnoreCase);
	FString ItemId;
	bool bPreviousOn = true;
	if (bOwn)
	{
		if (!EquippedRestraints.Contains(Slot))
		{
			return;
		}
		ItemId = GetEquippedRestraint(Slot);
		bPreviousOn = GetEquippedRestraintIsOn(Slot);
	}
	else
	{
		if (const FMyBondageLifeRemoteRestraintEntry* RemoteEntry = FindRemoteRestraintEntry(InAccountName, Slot))
		{
			ItemId = RemoteEntry->ItemId;
			bPreviousOn = RemoteEntry->bIsOn;
		}
		if (ItemId.IsEmpty() && bViewedTarget)
		{
			if (const FString* ViewedItem = ViewedRestraints.Find(Slot))
			{
				ItemId = *ViewedItem;
				bPreviousOn = GetViewedRestraintIsOn(Slot);
			}
		}
		if (ItemId.IsEmpty())
		{
			return;
		}
	}

	if (bPreviousOn == bIsOn)
	{
		return;
	}

	// Optimistic local update.
	if (bOwn)
	{
		EquippedRestraintOnStates.Add(Slot, bIsOn);
	}
	else
	{
		if (FMyBondageLifeRemoteRestraintEntry* RemoteEntry = FindRemoteRestraintEntry(InAccountName, Slot))
		{
			RemoteEntry->bIsOn = bIsOn;
		}
		if (bViewedTarget)
		{
			ViewedRestraintOnStates.Add(Slot, bIsOn);
		}
	}
	if (bOwn || bViewedTarget)
	{
		OnRestraintsChanged.Broadcast();
	}
	if (!bOwn)
	{
		OnRemoteRestraintsChanged.Broadcast(InAccountName);
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetBoolField(TEXT("isOn"), bIsOn);
	const FString Path = FString::Printf(TEXT("/users/%s/restraints/%d/power"), *Target, Slot);
	TWeakObjectPtr<UMyBondageLifeAccountSubsystem> WeakThis(this);
	SendFriendApiRequest(TEXT("PUT"), Path, Body,
		[WeakThis, Target, InAccountName, Slot, bIsOn, bPreviousOn, bOwn, bViewedTarget, ItemId, TargetDisplayName]
		(bool bOk, int32 StatusCode, const TSharedPtr<FJsonObject>& Json)
		{
			UMyBondageLifeAccountSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			if (bOk)
			{
				bool bConfirmedOn = bIsOn;
				if (Json)
				{
					Json->TryGetBoolField(TEXT("isOn"), bConfirmedOn);
				}
				if (bOwn)
				{
					Self->EquippedRestraintOnStates.Add(Slot, bConfirmedOn);
				}
				else
				{
					if (FMyBondageLifeRemoteRestraintEntry* RemoteEntry = Self->FindRemoteRestraintEntry(InAccountName, Slot))
					{
						RemoteEntry->bIsOn = bConfirmedOn;
					}
					if (bViewedTarget)
					{
						Self->ViewedRestraintOnStates.Add(Slot, bConfirmedOn);
					}
				}
				if (bOwn || bViewedTarget)
				{
					Self->OnRestraintsChanged.Broadcast();
				}
				if (!bOwn)
				{
					Self->OnRemoteRestraintsChanged.Broadcast(InAccountName);
				}
				Self->AnnouncePowerChange(bOwn ? FString() : InAccountName, ItemId, bConfirmedOn, TargetDisplayName);
				return;
			}

			UE_LOG(LogMyBondageLife, Warning, TEXT("Restraint power: save failed %s slot=%d isOn=%d (%d)."),
				*Target, Slot, bIsOn ? 1 : 0, StatusCode);
			if (bOwn)
			{
				if (Self->GetEquippedRestraintIsOn(Slot) == bIsOn)
				{
					Self->EquippedRestraintOnStates.Add(Slot, bPreviousOn);
				}
				Self->OnRestraintsChanged.Broadcast();
			}
			else
			{
				if (FMyBondageLifeRemoteRestraintEntry* RemoteEntry = Self->FindRemoteRestraintEntry(InAccountName, Slot))
				{
					if (RemoteEntry->bIsOn == bIsOn)
					{
						RemoteEntry->bIsOn = bPreviousOn;
					}
				}
				if (bViewedTarget && Self->GetViewedRestraintIsOn(Slot) == bIsOn)
				{
					Self->ViewedRestraintOnStates.Add(Slot, bPreviousOn);
				}
				if (bViewedTarget)
				{
					Self->OnRestraintsChanged.Broadcast();
				}
				Self->OnRemoteRestraintsChanged.Broadcast(InAccountName);
			}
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
