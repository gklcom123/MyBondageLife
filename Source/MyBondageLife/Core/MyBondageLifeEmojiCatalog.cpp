// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeEmojiCatalog.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Engine/DataTable.h"
#include "MyBondageLife.h"
#include "UObject/UnrealType.h"

namespace
{
	const TCHAR* EmojiTablePath = TEXT("/Game/DataTable/DT_Emoji.DT_Emoji");

	bool MatchesName(const FProperty* Property, const TCHAR* Prefix)
	{
		return Property->GetName().StartsWith(Prefix, ESearchCase::IgnoreCase);
	}

	void ReadObject(const UScriptStruct* RowStruct, const uint8* RowData,
		const TCHAR* Prefix, UClass* ExpectedClass, TSoftObjectPtr<>& OutPtr)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			if (!MatchesName(*It, Prefix))
			{
				continue;
			}
			if (const FSoftObjectProperty* SoftProperty = CastField<FSoftObjectProperty>(*It))
			{
				const FSoftObjectPtr Value = SoftProperty->GetPropertyValue_InContainer(RowData);
				if (!Value.IsNull())
				{
					OutPtr = TSoftObjectPtr<>(Value.ToSoftObjectPath());
				}
				return;
			}
			if (const FObjectProperty* ObjectProperty = CastField<FObjectProperty>(*It))
			{
				if (UObject* Value = ObjectProperty->GetObjectPropertyValue_InContainer(RowData))
				{
					if (Value->IsA(ExpectedClass))
					{
						OutPtr = TSoftObjectPtr<>(FSoftObjectPath(Value));
					}
				}
				return;
			}
		}
	}
}

TArray<FMyBondageLifeEmojiItem> FMyBondageLifeEmojiCatalog::Items;
static bool GEmojiLoaded = false;

void FMyBondageLifeEmojiCatalog::Refresh()
{
	Items.Reset();
	GEmojiLoaded = true;

	const UDataTable* Table = LoadObject<UDataTable>(nullptr, EmojiTablePath);
	if (!Table)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Emoji: %s not found."), EmojiTablePath);
		return;
	}

	const UScriptStruct* RowStruct = Table->GetRowStruct();
	if (!RowStruct)
	{
		return;
	}

	for (const FName& RowName : Table->GetRowNames())
	{
		const uint8* RowData = Table->FindRowUnchecked(RowName);
		if (!RowData)
		{
			continue;
		}

		FMyBondageLifeEmojiItem Item;
		Item.RowId = RowName;

		TSoftObjectPtr<> BodyPtr;
		ReadObject(RowStruct, RowData, TEXT("BodyAnmi"), UAnimSequence::StaticClass(), BodyPtr);
		Item.BodyAnmi = TSoftObjectPtr<UAnimSequence>(BodyPtr.ToSoftObjectPath());

		TSoftObjectPtr<> FacePtr;
		ReadObject(RowStruct, RowData, TEXT("FaceAnmi"), UAnimMontage::StaticClass(), FacePtr);
		Item.FaceAnmi = TSoftObjectPtr<UAnimMontage>(FacePtr.ToSoftObjectPath());

		if (!Item.BodyAnmi.IsNull() && !Item.FaceAnmi.IsNull())
		{
			Items.Add(Item);
		}
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Emoji: loaded %d row(s)."), Items.Num());
}

void FMyBondageLifeEmojiCatalog::EnsureLoaded()
{
	if (!GEmojiLoaded)
	{
		Refresh();
	}
}

const TArray<FMyBondageLifeEmojiItem>& FMyBondageLifeEmojiCatalog::GetItems()
{
	EnsureLoaded();
	return Items;
}

const FMyBondageLifeEmojiItem* FMyBondageLifeEmojiCatalog::FindByBodySequence(const UAnimSequence* Sequence)
{
	EnsureLoaded();
	if (!Sequence)
	{
		return nullptr;
	}
	for (const FMyBondageLifeEmojiItem& Item : Items)
	{
		if (Item.BodyAnmi.Get() == Sequence)
		{
			return &Item;
		}
	}
	return nullptr;
}

UAnimMontage* FMyBondageLifeEmojiCatalog::GetFaceMontageForBodySequence(const UAnimSequence* Sequence)
{
	const FMyBondageLifeEmojiItem* Item = FindByBodySequence(Sequence);
	return Item ? Item->FaceAnmi.LoadSynchronous() : nullptr;
}
