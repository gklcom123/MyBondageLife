// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyBondageLifeBgmCatalog.h"

#include "Engine/DataTable.h"
#include "Sound/SoundCue.h"
#include "MyBondageLife.h"
#include "UObject/UnrealType.h"

namespace
{
	const TCHAR* BgmTablePath = TEXT("/Game/DataTable/DT_BGMList.DT_BGMList");

	int32 IdFromRowName(const FName& RowName)
	{
		const FString Text = RowName.ToString();
		if (Text.IsEmpty()) { return 0; }
		for (const TCHAR Ch : Text)
		{
			if (Ch < TEXT('0') || Ch > TEXT('9')) { return 0; }
		}
		return FCString::Atoi(*Text);
	}

	int32 ReadRowId(const UScriptStruct* RowStruct, const uint8* RowData)
	{
		for (TFieldIterator<FIntProperty> It(RowStruct); It; ++It)
		{
			if (It->GetName().StartsWith(TEXT("ID"), ESearchCase::IgnoreCase))
			{
				return It->GetPropertyValue_InContainer(RowData);
			}
		}
		return 0;
	}

	USoundCue* ReadCue(const UScriptStruct* RowStruct, const uint8* RowData)
	{
		for (TFieldIterator<FObjectProperty> It(RowStruct); It; ++It)
		{
			if (!It->GetName().Contains(TEXT("Bgm"), ESearchCase::IgnoreCase)) { continue; }
			if (USoundCue* Cue = Cast<USoundCue>(It->GetObjectPropertyValue_InContainer(RowData)))
			{
				return Cue;
			}
		}
		for (TFieldIterator<FSoftObjectProperty> It(RowStruct); It; ++It)
		{
			if (!It->GetName().Contains(TEXT("Bgm"), ESearchCase::IgnoreCase)) { continue; }
			const FSoftObjectPtr Value = It->GetPropertyValue_InContainer(RowData);
			if (!Value.IsNull())
			{
				return Cast<USoundCue>(Value.LoadSynchronous());
			}
		}
		return nullptr;
	}

	void ReadRowName(const UScriptStruct* RowStruct, const uint8* RowData, FMyBondageLifeBgmItem& Item)
	{
		for (TFieldIterator<FTextProperty> It(RowStruct); It; ++It)
		{
			if (It->GetName().Contains(TEXT("Name"), ESearchCase::IgnoreCase))
			{
				Item.Name = It->GetPropertyValue_InContainer(RowData).ToString();
				if (!Item.Name.IsEmpty()) { return; }
			}
		}
		for (TFieldIterator<FStrProperty> It(RowStruct); It; ++It)
		{
			if (It->GetName().Contains(TEXT("Name"), ESearchCase::IgnoreCase))
			{
				Item.Name = It->GetPropertyValue_InContainer(RowData);
				if (!Item.Name.IsEmpty()) { return; }
			}
		}
	}
}

TArray<FMyBondageLifeBgmItem> FMyBondageLifeBgmCatalog::Items;
bool FMyBondageLifeBgmCatalog::bLoaded = false;

void FMyBondageLifeBgmCatalog::Refresh()
{
	Items.Reset();
	bLoaded = true;
	const UDataTable* Table = LoadObject<UDataTable>(nullptr, BgmTablePath);
	if (!Table)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("BGM: %s not found."), BgmTablePath);
		return;
	}
	const UScriptStruct* RowStruct = Table->GetRowStruct();
	if (!RowStruct) { return; }

	for (const FName& RowName : Table->GetRowNames())
	{
		const uint8* RowData = Table->FindRowUnchecked(RowName);
		if (!RowData) { continue; }
		FMyBondageLifeBgmItem Item;
		Item.RowName = RowName;
		const int32 NamedId = IdFromRowName(RowName);
		Item.Id = NamedId > 0 ? NamedId : ReadRowId(RowStruct, RowData);
		if (Item.Id <= 0) { continue; }
		if (USoundCue* Cue = ReadCue(RowStruct, RowData)) { Item.Bgm = Cue; }
		ReadRowName(RowStruct, RowData, Item);
		Items.Add(Item);
	}
	Items.Sort([](const FMyBondageLifeBgmItem& A, const FMyBondageLifeBgmItem& B) { return A.Id < B.Id; });
	UE_LOG(LogMyBondageLife, Log, TEXT("BGM: %d item(s) loaded."), Items.Num());
}

void FMyBondageLifeBgmCatalog::EnsureLoaded()
{
	if (!bLoaded) { Refresh(); }
}

const TArray<FMyBondageLifeBgmItem>& FMyBondageLifeBgmCatalog::GetItems()
{
	EnsureLoaded();
	return Items;
}

int32 FMyBondageLifeBgmCatalog::GetItemCount()
{
	EnsureLoaded();
	return Items.Num();
}

const FMyBondageLifeBgmItem* FMyBondageLifeBgmCatalog::Find(int32 BgmId)
{
	EnsureLoaded();
	return Items.FindByPredicate([BgmId](const FMyBondageLifeBgmItem& Item) { return Item.Id == BgmId; });
}

int32 FMyBondageLifeBgmCatalog::ClampId(int32 BgmId)
{
	EnsureLoaded();
	if (Items.Num() == 0) { return 1; }
	if (BgmId < Items[0].Id) { return Items[0].Id; }
	for (const FMyBondageLifeBgmItem& Item : Items) { if (Item.Id == BgmId) { return Item.Id; } }
	for (int32 Index = Items.Num() - 1; Index >= 0; --Index) { if (Items[Index].Id <= BgmId) { return Items[Index].Id; } }
	return Items[0].Id;
}

int32 FMyBondageLifeBgmCatalog::StepId(int32 BgmId, int32 Delta)
{
	EnsureLoaded();
	if (Items.Num() == 0) { return 1; }
	int32 CurrentIndex = 0;
	const int32 Current = ClampId(BgmId);
	for (int32 Index = 0; Index < Items.Num(); ++Index) { if (Items[Index].Id == Current) { CurrentIndex = Index; break; } }
	return Items[FMath::Clamp(CurrentIndex + Delta, 0, Items.Num() - 1)].Id;
}

USoundCue* FMyBondageLifeBgmCatalog::LoadCue(int32 BgmId)
{
	if (const FMyBondageLifeBgmItem* Item = Find(BgmId)) { return Item->Bgm.LoadSynchronous(); }
	return nullptr;
}

FString FMyBondageLifeBgmCatalog::GetDisplayName(int32 BgmId)
{
	if (const FMyBondageLifeBgmItem* Item = Find(BgmId)) { return Item->Name; }
	return FString();
}
