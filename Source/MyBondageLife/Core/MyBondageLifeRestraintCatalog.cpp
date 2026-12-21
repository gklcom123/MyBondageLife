// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyBondageLifeRestraintCatalog.h"

#include "Animation/AnimMontage.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundCue.h"
#include "Engine/Texture2D.h"
#include "MyBondageLife.h"
#include "UObject/UnrealType.h"

namespace
{
	const TCHAR* RestraintTablePath = TEXT("/Game/DataTable/DT_Restraint.DT_Restraint");

	/** True when the property name starts with one of the accepted prefixes. */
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

	/** Strips the Blueprint rename suffix `_<index>_<32 hex>` from a property name. */
	FString BasePropertyName(const FProperty* Property)
	{
		const FString Name = Property->GetName();
		int32 LastSep = INDEX_NONE;
		if (!Name.FindLastChar(TEXT('_'), LastSep))
		{
			return Name;
		}
		int32 PrevSep = INDEX_NONE;
		if (!Name.Left(LastSep).FindLastChar(TEXT('_'), PrevSep))
		{
			return Name;
		}
		const FString Suffix = Name.Mid(LastSep + 1);
		const FString IndexPart = Name.Mid(PrevSep + 1, LastSep - PrevSep - 1);
		if (Suffix.Len() != 32 || IndexPart.IsEmpty())
		{
			return Name;
		}
		for (const TCHAR C : Suffix)
		{
			if (!FChar::IsHexDigit(C))
			{
				return Name;
			}
		}
		for (const TCHAR C : IndexPart)
		{
			if (!FChar::IsDigit(C))
			{
				return Name;
			}
		}
		return Name.Left(PrevSep);
	}

	bool MatchesBaseName(const FProperty* Property, const TCHAR* BaseName)
	{
		return BasePropertyName(Property).Equals(BaseName, ESearchCase::IgnoreCase);
	}

	bool HasBaseProperty(const UScriptStruct* RowStruct, const TCHAR* BaseName)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			if (MatchesBaseName(*It, BaseName))
			{
				return true;
			}
		}
		return false;
	}

	bool ReadBool(const UScriptStruct* RowStruct, const uint8* RowData, std::initializer_list<const TCHAR*> Prefixes)
	{
		for (TFieldIterator<FBoolProperty> It(RowStruct); It; ++It)
		{
			if (MatchesName(*It, Prefixes))
			{
				return It->GetPropertyValue_InContainer(RowData);
			}
		}
		return false;
	}

	/** True when a property with one of the accepted prefixes exists at all. */
	bool HasProperty(const UScriptStruct* RowStruct, std::initializer_list<const TCHAR*> Prefixes)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			if (MatchesName(*It, Prefixes))
			{
				return true;
			}
		}
		return false;
	}

	/** Reads a string array property (e.g. HideBodyPart). */
	void ReadStringArray(const UScriptStruct* RowStruct, const uint8* RowData,
		std::initializer_list<const TCHAR*> Prefixes, TArray<FString>& OutValues)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			if (!MatchesName(*It, Prefixes))
			{
				continue;
			}

			const FArrayProperty* ArrayProperty = CastField<FArrayProperty>(*It);
			if (!ArrayProperty)
			{
				return;
			}

			const FStrProperty* InnerProperty = CastField<FStrProperty>(ArrayProperty->Inner);
			if (!InnerProperty)
			{
				return;
			}

			FScriptArrayHelper Helper(ArrayProperty, ArrayProperty->ContainerPtrToValuePtr<void>(RowData));
			for (int32 Index = 0; Index < Helper.Num(); ++Index)
			{
				const FString Value = *reinterpret_cast<const FString*>(Helper.GetRawPtr(Index));
				if (!Value.IsEmpty())
				{
					OutValues.Add(Value);
				}
			}
			return;
		}
	}
	int32 ReadInt(const UScriptStruct* RowStruct, const uint8* RowData, std::initializer_list<const TCHAR*> Prefixes)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			if (!MatchesName(*It, Prefixes))
			{
				continue;
			}

			if (const FEnumProperty* EnumProperty = CastField<FEnumProperty>(*It))
			{
				if (const FNumericProperty* Underlying = EnumProperty->GetUnderlyingProperty())
				{
					const void* ValuePtr = EnumProperty->ContainerPtrToValuePtr<void>(RowData);
					return static_cast<int32>(Underlying->GetSignedIntPropertyValue(ValuePtr));
				}
			}

			if (const FByteProperty* ByteProperty = CastField<FByteProperty>(*It))
			{
				return static_cast<int32>(ByteProperty->GetPropertyValue_InContainer(RowData));
			}

			if (const FIntProperty* IntProperty = CastField<FIntProperty>(*It))
			{
				return IntProperty->GetPropertyValue_InContainer(RowData);
			}
		}
		return 0;
	}

	/** Reads a float column (Libido may be float or int in the table). */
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

			if (const FByteProperty* ByteProperty = CastField<FByteProperty>(*It))
			{
				return static_cast<float>(ByteProperty->GetPropertyValue_InContainer(RowData));
			}
			if (const FIntProperty* IntProperty = CastField<FIntProperty>(*It))
			{
				return static_cast<float>(IntProperty->GetPropertyValue_InContainer(RowData));
			}
			if (const FInt64Property* Int64Property = CastField<FInt64Property>(*It))
			{
				return static_cast<float>(Int64Property->GetPropertyValue_InContainer(RowData));
			}
		}
		return 0.0f;
	}



	/** Reads a Name property (also accepts String/Text, for convenience). */
	FName ReadItemId(const UScriptStruct* RowStruct, const uint8* RowData, const TCHAR* PropertyName)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			// DataTable 里的成员名可能带后缀（如 MustEquipId_），用前缀匹配。
			if (!It->GetName().StartsWith(PropertyName, ESearchCase::IgnoreCase))
			{
				continue;
			}
			if (const FNameProperty* NameProperty = CastField<FNameProperty>(*It))
			{
				return NameProperty->GetPropertyValue_InContainer(RowData);
			}
			if (const FStrProperty* StringProperty = CastField<FStrProperty>(*It))
			{
				return FName(*StringProperty->GetPropertyValue_InContainer(RowData));
			}
			if (const FTextProperty* TextProperty = CastField<FTextProperty>(*It))
			{
				return FName(*TextProperty->GetPropertyValue_InContainer(RowData).ToString());
			}
		}
		return NAME_None;
	}
	/** Reads the display name (text / string / name property). */
	FString ReadName(const UScriptStruct* RowStruct, const uint8* RowData)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			if (!MatchesName(*It, { TEXT("Name") }))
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
	/** Reads an object reference of the requested class (hard or soft reference). */
	void ReadObjectRef(
		const UScriptStruct* RowStruct,
		const uint8* RowData,
		std::initializer_list<const TCHAR*> Prefixes,
		UClass* ExpectedClass,
		FSoftObjectPtr& OutPtr)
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
					OutPtr = Value;
				}
				return;
			}

			if (const FObjectProperty* ObjectProperty = CastField<FObjectProperty>(*It))
			{
				if (UObject* Value = ObjectProperty->GetObjectPropertyValue_InContainer(RowData))
				{
					if (Value->IsA(ExpectedClass))
					{
						OutPtr = FSoftObjectPtr(Value);
					}
				}
				return;
			}
		}
	}

	/** Exact-base-name variants for columns whose names prefix-collide (Libido / Libido_1...). */
	int32 ReadIntBase(const UScriptStruct* RowStruct, const uint8* RowData, const TCHAR* BaseName)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			if (!MatchesBaseName(*It, BaseName))
			{
				continue;
			}
			if (const FIntProperty* IntProperty = CastField<FIntProperty>(*It))
			{
				return IntProperty->GetPropertyValue_InContainer(RowData);
			}
			if (const FByteProperty* ByteProperty = CastField<FByteProperty>(*It))
			{
				return static_cast<int32>(ByteProperty->GetPropertyValue_InContainer(RowData));
			}
			if (const FInt64Property* Int64Property = CastField<FInt64Property>(*It))
			{
				return static_cast<int32>(Int64Property->GetPropertyValue_InContainer(RowData));
			}
		}
		return 0;
	}

	float ReadFloatBase(const UScriptStruct* RowStruct, const uint8* RowData, const TCHAR* BaseName)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			if (!MatchesBaseName(*It, BaseName))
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
			if (const FByteProperty* ByteProperty = CastField<FByteProperty>(*It))
			{
				return static_cast<float>(ByteProperty->GetPropertyValue_InContainer(RowData));
			}
			if (const FInt64Property* Int64Property = CastField<FInt64Property>(*It))
			{
				return static_cast<float>(Int64Property->GetPropertyValue_InContainer(RowData));
			}
		}
		return 0.0f;
	}

	void ReadObjectRefBase(const UScriptStruct* RowStruct, const uint8* RowData, const TCHAR* BaseName,
		UClass* ExpectedClass, FSoftObjectPtr& OutPtr)
	{
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			if (!MatchesBaseName(*It, BaseName))
			{
				continue;
			}
			if (const FSoftObjectProperty* SoftProperty = CastField<FSoftObjectProperty>(*It))
			{
				const FSoftObjectPtr Value = SoftProperty->GetPropertyValue_InContainer(RowData);
				if (!Value.IsNull())
				{
					OutPtr = Value;
				}
				return;
			}
			if (const FObjectProperty* ObjectProperty = CastField<FObjectProperty>(*It))
			{
				if (UObject* Value = ObjectProperty->GetObjectPropertyValue_InContainer(RowData))
				{
					if (Value->IsA(ExpectedClass))
					{
						OutPtr = FSoftObjectPtr(Value);
					}
				}
				return;
			}
		}
	}
}

TArray<FMyBondageLifeRestraintItem> FMyBondageLifeRestraintCatalog::Items;
bool FMyBondageLifeRestraintCatalog::bLoaded = false;

float FMyBondageLifeRestraintItem::GetLibidoForGear(int32 CurrentGear) const
{
	const int32 Gear = FMath::Clamp(CurrentGear, 1, GetEffectiveMaxGear());
	if (Gear == 3) { return Libido2; }
	if (Gear == 2) { return Libido1; }
	return Libido;
}

float FMyBondageLifeRestraintItem::GetElecForGear(int32 CurrentGear) const
{
	const int32 Gear = FMath::Clamp(CurrentGear, 1, GetEffectiveMaxGear());
	if (Gear == 3) { return Elec2; }
	if (Gear == 2) { return Elec1; }
	return Elec;
}

void FMyBondageLifeRestraintCatalog::Refresh()
{
	Items.Reset();
	bLoaded = true;

	const UDataTable* Table = LoadObject<UDataTable>(nullptr, RestraintTablePath);
	if (!Table)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Restraint: %s not found."), RestraintTablePath);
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

		FMyBondageLifeRestraintItem Item;
		Item.ItemId = RowName;
		Item.Name = ReadName(RowStruct, RowData);
		Item.Slot = FMath::Clamp(ReadInt(RowStruct, RowData, { TEXT("Slot") }), 0, SlotCount - 1);

		// The struct has a typo ("RestranitArm?"), so accept both spellings.
		Item.bRestraintArm = ReadBool(RowStruct, RowData, { TEXT("RestranitArm"), TEXT("RestraintArm"), TEXT("RestranitArm?"), TEXT("RestraintArm?") });
		Item.bInGag = ReadBool(RowStruct, RowData, { TEXT("InGag"), TEXT("InGag?") });
		Item.bInPlug = ReadBool(RowStruct, RowData, { TEXT("InPlug"), TEXT("InPlug?") });
		Item.bIsBlind = ReadBool(RowStruct, RowData, { TEXT("IsBlind"), TEXT("IsBlind?") });
		Item.BlindLevel = FMath::Clamp(ReadInt(RowStruct, RowData, { TEXT("BlindLevel"), TEXT("BlindLevel?") }), 0, 3);
		ReadStringArray(RowStruct, RowData, { TEXT("HideBodyPart"), TEXT("HideBodyPart?") }, Item.HideBodyParts);

	// IgnoreOutfitHide：枚举数组（Enum_OutfitSlot），按字节读取。
	for (TFieldIterator<FArrayProperty> It(RowStruct); It; ++It)
	{
		if (!It->GetName().Contains(TEXT("IgnoreOutfitHide"), ESearchCase::IgnoreCase)) { continue; }
		FScriptArrayHelper Helper(*It, It->ContainerPtrToValuePtr<void>(RowData));
		const FProperty* Inner = It->Inner;
		for (int32 ElemIndex = 0; ElemIndex < Helper.Num(); ++ElemIndex)
		{
			const uint8* ElemPtr = Helper.GetRawPtr(ElemIndex);
			if (const FByteProperty* ByteProp = CastField<FByteProperty>(Inner))
			{
				Item.IgnoreOutfitHideSlots.Add(ByteProp->GetPropertyValue(ElemPtr));
			}
			else if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(Inner))
			{
				if (const FNumericProperty* NumProp = CastField<FNumericProperty>(EnumProp->GetUnderlyingProperty()))
				{
					Item.IgnoreOutfitHideSlots.Add(static_cast<uint8>(NumProp->GetUnsignedIntPropertyValue(ElemPtr)));
				}
			}
		}
	}
		Item.bRestraintLeg = ReadBool(RowStruct, RowData, { TEXT("RestranitLeg"), TEXT("RestraintLeg"), TEXT("RestranitLeg?"), TEXT("RestraintLeg?") });
		Item.LegBoundType = ReadInt(RowStruct, RowData, { TEXT("LegBoundType") });
		Item.bCantMove = ReadBool(RowStruct, RowData, { TEXT("CantMove"), TEXT("CantMove?") });
		Item.bInPetMode = ReadBool(RowStruct, RowData, { TEXT("InPetMode") });

		// 口部道具的枚举类型（Enum_GagType）。旧表没有这一列时 bHasGagType 为 false。
		Item.bCantVisiable = ReadBool(RowStruct, RowData, { TEXT("CantVisiable"), TEXT("CantVisible") });
		// 这些字段名前缀互相包含（Libido / Libido_1 / Libido_2、Elec / Elec_1 / Elec_2、
		// Sound / SoundPlayCd），必须按去掉 Blueprint 后缀后的完整字段名匹配。
		Item.Libido = ReadFloatBase(RowStruct, RowData, TEXT("Libido"));
		Item.Libido1 = ReadFloatBase(RowStruct, RowData, TEXT("Libido_1"));
		Item.Libido2 = ReadFloatBase(RowStruct, RowData, TEXT("Libido_2"));
		Item.Elec = ReadFloatBase(RowStruct, RowData, TEXT("Elec"));
		Item.Elec1 = ReadFloatBase(RowStruct, RowData, TEXT("Elec_1"));
		Item.Elec2 = ReadFloatBase(RowStruct, RowData, TEXT("Elec_2"));
		Item.MaxGear = HasBaseProperty(RowStruct, TEXT("Gear"))
			? FMath::Clamp(ReadIntBase(RowStruct, RowData, TEXT("Gear")), 0, 3)
			: 1;
		Item.SoundPlayCd = ReadFloatBase(RowStruct, RowData, TEXT("SoundPlayCd"));
		Item.WearTime = ReadFloat(RowStruct, RowData, { TEXT("WearTime") });
		Item.StruggleTime = ReadFloat(RowStruct, RowData, { TEXT("Struggle_Time") });
		Item.StruggleLevel = ReadInt(RowStruct, RowData, { TEXT("Struggle_Level") });
		Item.MustEquipId = ReadItemId(RowStruct, RowData, TEXT("MustEquipId"));
		Item.Price = ReadFloat(RowStruct, RowData, { TEXT("Price") });
		Item.Ticket = ReadInt(RowStruct, RowData, { TEXT("Ticket") });
		Item.bShowInOwn = ReadBool(RowStruct, RowData, { TEXT("ShowInOwn") });
		if (Item.Price > 0.0f)
		{
			UE_LOG(LogMyBondageLife, Log, TEXT("Shop: restraint id=%s name=%s price=%.0f"), *Item.ItemId.ToString(), *Item.Name, Item.Price);
	}


		Item.bHasGagType = HasProperty(RowStruct, { TEXT("GagType") });
		Item.GagType = Item.bHasGagType ? ReadInt(RowStruct, RowData, { TEXT("GagType") }) : 0;

		FSoftObjectPtr Temp;
		ReadObjectRef(RowStruct, RowData, { TEXT("Mesh") }, USkeletalMesh::StaticClass(), Temp);
		Item.Mesh = TSoftObjectPtr<USkeletalMesh>(Temp.ToSoftObjectPath());
		Temp.Reset();

		ReadObjectRef(RowStruct, RowData, { TEXT("Icon") }, UTexture2D::StaticClass(), Temp);
		Item.Icon = TSoftObjectPtr<UTexture2D>(Temp.ToSoftObjectPath());
		Temp.Reset();

		ReadObjectRefBase(RowStruct, RowData, TEXT("Sound"), USoundCue::StaticClass(), Temp);
		Item.Sound = TSoftObjectPtr<USoundCue>(Temp.ToSoftObjectPath());
		Temp.Reset();

		ReadObjectRef(RowStruct, RowData, { TEXT("UpAnmi") }, UAnimMontage::StaticClass(), Temp);
		Item.UpAnmi = TSoftObjectPtr<UAnimMontage>(Temp.ToSoftObjectPath());
		Temp.Reset();

		ReadObjectRef(RowStruct, RowData, { TEXT("DownAnmi") }, UAnimMontage::StaticClass(), Temp);
		Item.DownAnmi = TSoftObjectPtr<UAnimMontage>(Temp.ToSoftObjectPath());

		Temp.Reset();
		ReadObjectRef(RowStruct, RowData, { TEXT("GagAnmi") }, UAnimMontage::StaticClass(), Temp);
		Item.GagAnmi = TSoftObjectPtr<UAnimMontage>(Temp.ToSoftObjectPath());


		UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: item %s slot=%d mesh=%d icon=%d upAnmi=%d"),
			*Item.ItemId.ToString(), Item.Slot, Item.Mesh.IsNull() ? 0 : 1, Item.Icon.IsNull() ? 0 : 1, Item.UpAnmi.IsNull() ? 0 : 1);

		Items.Add(Item);
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: %d item(s) loaded."), Items.Num());
}

void FMyBondageLifeRestraintCatalog::EnsureLoaded()
{
	if (!bLoaded)
	{
		Refresh();
	}
}

const TArray<FMyBondageLifeRestraintItem>& FMyBondageLifeRestraintCatalog::GetItems()
{
	EnsureLoaded();
	return Items;
}

const FMyBondageLifeRestraintItem* FMyBondageLifeRestraintCatalog::Find(FName ItemId)
{
	EnsureLoaded();

	for (const FMyBondageLifeRestraintItem& Item : Items)
	{
		if (Item.ItemId == ItemId)
		{
			return &Item;
		}
	}

	return nullptr;
}

TArray<const FMyBondageLifeRestraintItem*> FMyBondageLifeRestraintCatalog::GetItemsForSlot(int32 Slot)
{
	EnsureLoaded();

	TArray<const FMyBondageLifeRestraintItem*> Result;
	for (const FMyBondageLifeRestraintItem& Item : Items)
	{
		if (Item.Slot == Slot)
		{
			Result.Add(&Item);
		}
	}

	return Result;
}

FString FMyBondageLifeRestraintCatalog::GetSlotName(int32 Slot)
{
	// "嘴部 / 项圈 / 上身拘束 / 下身拘束 / 脚部拘束 / 固定位拘束 / 乳头配件 / 耳部配件 / 鼻孔配件 / 下身配件1-3"
	static const TCHAR* Names[SlotCount] = {
		TEXT("\u5634\u90E8"),
		TEXT("\u9879\u5708"),
		TEXT("\u4E0A\u8EAB\u62D8\u675F"),
		TEXT("\u4E0B\u8EAB\u62D8\u675F"),
		TEXT("\u811A\u90E8\u62D8\u675F"),
		TEXT("\u56FA\u5B9A\u4F4D\u62D8\u675F"),
		TEXT("\u4E73\u5934\u914D\u4EF6"),
		TEXT("\u8033\u90E8\u914D\u4EF6"),
		TEXT("\u9F3B\u5B54\u914D\u4EF6"),
		TEXT("\u4E0B\u8EAB\u914D\u4EF61"),
		TEXT("\u4E0B\u8EAB\u914D\u4EF62"),
		TEXT("\u4E0B\u8EAB\u914D\u4EF63"),
		TEXT("\u773C\u7F69"),
		TEXT("小玩具1"),
		TEXT("小玩具2"),
		TEXT("小玩具3"),
		TEXT("\u5176\u4ED6"),
	};

	return FMath::IsWithinInclusive(Slot, 0, SlotCount - 1) ? FString(Names[Slot]) : FString();
}

USkeletalMesh* FMyBondageLifeRestraintCatalog::LoadMesh(FName ItemId)
{
	const FMyBondageLifeRestraintItem* Item = Find(ItemId);
	return Item ? Item->Mesh.LoadSynchronous() : nullptr;
}

UTexture2D* FMyBondageLifeRestraintCatalog::LoadIcon(FName ItemId)
{
	const FMyBondageLifeRestraintItem* Item = Find(ItemId);
	return Item ? Item->Icon.LoadSynchronous() : nullptr;
}

FString FMyBondageLifeRestraintCatalog::GetDisplayName(FName ItemId)
{
	if (const FMyBondageLifeRestraintItem* Item = Find(ItemId))
	{
		if (!Item->Name.IsEmpty())
		{
			return Item->Name;
		}
	}

	return ItemId.ToString();
}

int32 FMyBondageLifeRestraintCatalog::GetColorChannelMask(FName ItemId)
{
	static TMap<FName, int32> Cache;
	if (const int32* Cached = Cache.Find(ItemId))
	{
		return *Cached;
	}

	int32 Mask = 0;
	USkeletalMesh* Mesh = LoadMesh(ItemId);
	if (Mesh)
	{
		for (const FSkeletalMaterial& MaterialSlot : Mesh->GetMaterials())
		{
			UMaterialInterface* Material = MaterialSlot.MaterialInterface;
			if (!Material)
			{
				continue;
			}

			for (int32 Channel = 1; Channel <= 3; ++Channel)
			{
				FLinearColor Dummy;
				if (Material->GetVectorParameterValue(
					FMaterialParameterInfo(*FString::Printf(TEXT("Color%d"), Channel)), Dummy))
				{
					Mask |= (1 << (Channel - 1));
				}
			}
		}
	}

	Cache.Add(ItemId, Mask);
	return Mask;
}
USkeletalMesh* FMyBondageLifeRestraintCatalog::LoadWornMesh(FName ItemId)
{
	const FMyBondageLifeRestraintItem* Item = Find(ItemId);
	return Item ? Item->Mesh.LoadSynchronous() : nullptr;
}

UTexture2D* FMyBondageLifeRestraintCatalog::LoadEmptySlotIcon()
{
	static TWeakObjectPtr<UTexture2D> CachedIcon;
	if (CachedIcon.IsValid())
	{
		return CachedIcon.Get();
	}

	UTexture2D* Icon = LoadObject<UTexture2D>(nullptr, TEXT("/Game/2DAssest/UI/nothing.nothing"));
	CachedIcon = Icon;
	return Icon;
}
