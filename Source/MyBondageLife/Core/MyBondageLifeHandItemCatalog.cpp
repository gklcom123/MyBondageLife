// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeHandItemCatalog.h"

#include "Animation/AnimMontage.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "MyBondageLife.h"
#include "UObject/UnrealType.h"

namespace
{
	const TCHAR* HandItemTablePath = TEXT("/Game/DataTable/DT_HandItem.DT_HandItem");

	bool MatchesName(const FProperty* Property, std::initializer_list<const TCHAR*> Prefixes)
	{
		const FString Name = Property->GetName();
		for (const TCHAR* Prefix : Prefixes)
		{
			if (Name.StartsWith(Prefix, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	bool ReadBool(const UScriptStruct* RowStruct, const uint8* RowData, std::initializer_list<const TCHAR*> Names)
	{
		for (TFieldIterator<FBoolProperty> It(RowStruct); It; ++It)
		{
			if (MatchesName(*It, Names))
			{
				return It->GetPropertyValue_InContainer(RowData);
			}
		}
		return false;
	}

	float ReadFloat(const UScriptStruct* RowStruct, const uint8* RowData, std::initializer_list<const TCHAR*> Prefixes)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			if (!MatchesName(*It, Prefixes))
			{
				continue;
			}

			if (const FFloatProperty* FloatProperty = CastField<FFloatProperty>(*It))
			{
				return FloatProperty->GetPropertyValue_InContainer(RowData);
			}
			if (const FDoubleProperty* DoubleProperty = CastField<FDoubleProperty>(*It))
			{
				return static_cast<float>(DoubleProperty->GetPropertyValue_InContainer(RowData));
			}
			if (const FIntProperty* IntProperty = CastField<FIntProperty>(*It))
			{
				return static_cast<float>(IntProperty->GetPropertyValue_InContainer(RowData));
			}
		}
		return 0.0f;
	}

	FString ReadString(const UScriptStruct* RowStruct, const uint8* RowData, std::initializer_list<const TCHAR*> Prefixes)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			if (!MatchesName(*It, Prefixes))
			{
				continue;
			}

			if (const FTextProperty* TextProperty = CastField<FTextProperty>(*It))
			{
				return TextProperty->GetPropertyValue_InContainer(RowData).ToString();
			}
			if (const FStrProperty* StringProperty = CastField<FStrProperty>(*It))
			{
				return StringProperty->GetPropertyValue_InContainer(RowData);
			}
			if (const FNameProperty* NameProperty = CastField<FNameProperty>(*It))
			{
				return NameProperty->GetPropertyValue_InContainer(RowData).ToString();
			}
		}
		return FString();
	}

	void ReadSoftObject(
		const UScriptStruct* RowStruct,
		const uint8* RowData,
		std::initializer_list<const TCHAR*> Prefixes,
		UClass* ExpectedClass,
		TSoftObjectPtr<>& OutPtr)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			if (!MatchesName(*It, Prefixes))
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

TArray<FMyBondageLifeHandItem> FMyBondageLifeHandItemCatalog::Items;
bool FMyBondageLifeHandItemCatalog::bLoaded = false;

void FMyBondageLifeHandItemCatalog::Refresh()
{
	Items.Reset();
	bLoaded = true;

	const UDataTable* Table = LoadObject<UDataTable>(nullptr, HandItemTablePath);
	if (!Table)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("HandItem: %s not found."), HandItemTablePath);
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

		FMyBondageLifeHandItem Item;
		Item.ItemId = RowName;
		Item.Name = ReadString(RowStruct, RowData, { TEXT("Name") });
		Item.bHasLMBAction = ReadBool(RowStruct, RowData, { TEXT("HasLMBAction") });
		Item.bHasRMBAction = ReadBool(RowStruct, RowData, { TEXT("HasRMBAction") });
		Item.LMBTipText = ReadString(RowStruct, RowData, { TEXT("LMBTipText") });
		Item.RMBTipText = ReadString(RowStruct, RowData, { TEXT("RMBTipText") });
		Item.LMBTipChat = ReadString(RowStruct, RowData, { TEXT("LMBTipChat") });
		Item.RMBTipChat = ReadString(RowStruct, RowData, { TEXT("RMBTipChat") });
		Item.InteractionDistance = FMath::Max(0.0f, ReadFloat(RowStruct, RowData, { TEXT("InteractionDistance") }));

		TSoftObjectPtr<> MeshPtr;
		ReadSoftObject(RowStruct, RowData, { TEXT("ItemMesh") }, USkeletalMesh::StaticClass(), MeshPtr);
		Item.ItemMesh = TSoftObjectPtr<USkeletalMesh>(MeshPtr.ToSoftObjectPath());

		TSoftObjectPtr<> LMBAnimationPtr;
		ReadSoftObject(RowStruct, RowData, { TEXT("LMBAnimation") }, UAnimMontage::StaticClass(), LMBAnimationPtr);
		Item.LMBAnimation = TSoftObjectPtr<UAnimMontage>(LMBAnimationPtr.ToSoftObjectPath());

		TSoftObjectPtr<> RMBAnimationPtr;
		ReadSoftObject(RowStruct, RowData, { TEXT("RMBAnimation") }, UAnimMontage::StaticClass(), RMBAnimationPtr);
		Item.RMBAnimation = TSoftObjectPtr<UAnimMontage>(RMBAnimationPtr.ToSoftObjectPath());

		TSoftObjectPtr<> HandAnimationPtr;
		ReadSoftObject(RowStruct, RowData, { TEXT("HandAnimation") }, UAnimMontage::StaticClass(), HandAnimationPtr);
		Item.HandAnimation = TSoftObjectPtr<UAnimMontage>(HandAnimationPtr.ToSoftObjectPath());

		TSoftObjectPtr<> IconPtr;
		ReadSoftObject(RowStruct, RowData, { TEXT("Icon") }, UTexture2D::StaticClass(), IconPtr);
		Item.Icon = TSoftObjectPtr<UTexture2D>(IconPtr.ToSoftObjectPath());

		Items.Add(MoveTemp(Item));
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("HandItem: loaded %d row(s)."), Items.Num());
}

void FMyBondageLifeHandItemCatalog::EnsureLoaded()
{
	if (!bLoaded)
	{
		Refresh();
	}
}

const TArray<FMyBondageLifeHandItem>& FMyBondageLifeHandItemCatalog::GetItems()
{
	EnsureLoaded();
	return Items;
}

const FMyBondageLifeHandItem* FMyBondageLifeHandItemCatalog::Find(FName ItemId)
{
	EnsureLoaded();
	for (const FMyBondageLifeHandItem& Item : Items)
	{
		if (Item.ItemId == ItemId)
		{
			return &Item;
		}
	}
	return nullptr;
}
