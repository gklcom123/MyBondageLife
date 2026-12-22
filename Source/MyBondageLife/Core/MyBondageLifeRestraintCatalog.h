// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UAnimMontage;
class USkeletalMesh;
class USoundCue;
class UTexture2D;

/** One row of /Game/DataTable/DT_Restraint. */
struct FMyBondageLifeRestraintItem
{
	/** Row name, also the id stored on the account (e.g. "1"). */
	FName ItemId;

	/** Display name shown in the wardrobe. */
	FString Name;

	/** Enum_RestraintSlot value as an integer (0..16). */
	int32 Slot = 0;

	TSoftObjectPtr<USkeletalMesh> Mesh;
	TSoftObjectPtr<UTexture2D> Icon;
	TSoftObjectPtr<UAnimMontage> UpAnmi;

	/** Head only montage (gag). */
	TSoftObjectPtr<UAnimMontage> GagAnmi;
	TSoftObjectPtr<UAnimMontage> DownAnmi;

	bool bRestraintArm = false;
	bool bInGag = false;

	/** 耳罩：屏蔽听觉（别人说话按 GagType 混淆后显示）。 */
	bool bInPlug = false;

	/** 眼罩：BlindLevel 1..3 表示视野受限强度。 */
	bool bIsBlind = false;
	int32 BlindLevel = 0;

	/** 该拘束要隐藏的身体材质插槽名（upbody/leg/yab_fac/hand/...）。 */
	TArray<FString> HideBodyParts;
	/** ST_Restraint.IgnoreOutfitHide：这些衣物槽位的 HideBodyParts 不生效。 */
	TArray<uint8> IgnoreOutfitHideSlots;
	bool bRestraintLeg = false;

	/** 腿部拘束类型（Enum_LegBoundType），0=Leg_Free。 */
	int32 LegBoundType = 0;
	bool bCantMove = false;
	bool bInPetMode = false;

	/** Enum_GagType 的整数值（只对口部道具有效）。 */
	int32 GagType = 0;

	/** 该行是否真的带 GagType 列；旧数据可能没有这一列。 */
	bool bHasGagType = false;

	/** 性欲值增长速度，纯客户端字段（服务端不存）。 */
	float Libido = 0.0f;

	/** 电击频率（ST_Restraint.Elec）。人物身上所有生效拘束的 Elec 总和用于计算电击间隔。 */
	float Elec = 0.0f;

	/** 电击频率 2 档 / 3 档数值（ST_Restraint.Elec_1 / Elec_2）。 */
	float Elec1 = 0.0f;
	float Elec2 = 0.0f;

	/** 性欲值 2 档 / 3 档数值（ST_Restraint.Libido_1 / Libido_2）。 */
	float Libido1 = 0.0f;
	float Libido2 = 0.0f;

	/** 档位配置上限（ST_Restraint.Gear，0..3）。0/1 都是单档，0 表示没有档位 UI。 */
	int32 MaxGear = 1;

	/** 穿戴期间周期播放的音效（ST_Restraint.Sound / SoundPlayCd）。 */
	TSoftObjectPtr<USoundCue> Sound;
	float SoundPlayCd = 0.0f;

	/** 有效最大档位：0/1 配置按 1 处理。 */
	int32 GetEffectiveMaxGear() const { return FMath::Clamp(FMath::Max(1, MaxGear), 1, 3); }

	/** 当前档位对应的兴奋值增量。 */
	float GetLibidoForGear(int32 CurrentGear) const;

	/** 当前档位对应的电击频率。 */
	float GetElecForGear(int32 CurrentGear) const;

	/** 任意一档配置了电击频率，即视为电击玩具。 */
	bool IsElectricToy() const { return Elec > 0.0f || Elec1 > 0.0f || Elec2 > 0.0f; }

	/** 穿戴所需时间（秒）；<=0 表示瞬间穿戴。 */
	float WearTime = 0.0f;

	/** 挣扎：每轮限时（秒）。 <=0 表示不允许挣扎。 */
	float StruggleTime = 0.0f;

	/** 挣扎：每轮需要点击的箭头数量。 */
	int32 StruggleLevel = 0;

	/** 穿戴前置：必须先穿戴的另一件拘束 Id；None = 无前置。 */
	FName MustEquipId;

	/** 价格；0 = 免费（初始拥有）。 */
	float Price = 0.0f;
	int32 Ticket = 0;
	bool bShowInOwn = false;

	/** true = 不出现在拘束选择列表，但仍可被穿戴/脱下。 */
	bool bCantVisiable = false;
};

/**
 *  Read-only view of the restraint data table.
 *
 *  The table uses a Blueprint struct whose property names carry a rename suffix
 *  ("RestranitArm?_12_AB12..."), so fields are matched by prefix and type.
 */
class MYBONDAGELIFE_API FMyBondageLifeRestraintCatalog
{
public:

	static constexpr int32 SlotCount = 17;

	static void Refresh();
	static const TArray<FMyBondageLifeRestraintItem>& GetItems();

	/** Item by row name; null when unknown. */
	static const FMyBondageLifeRestraintItem* Find(FName ItemId);

	/** Items that belong to one slot, sorted by id. */
	static TArray<const FMyBondageLifeRestraintItem*> GetItemsForSlot(int32 Slot);

	/** Display name of a slot ("嘴部", "项圈", ...). */
	static FString GetSlotName(int32 Slot);

	/** Bitmask of Color1/2/3 found on the item's materials. */
	static int32 GetColorChannelMask(FName ItemId);

	/** Worn mesh of an item (null when the row has none). */
	static class USkeletalMesh* LoadWornMesh(FName ItemId);

	/** Loads the mesh of an equipped item. */
	static USkeletalMesh* LoadMesh(FName ItemId);

	/** Loads the icon of an item (may be null). */
	static UTexture2D* LoadIcon(FName ItemId);

	/** 空槽位占位图（nothing）。 */
	static UTexture2D* LoadEmptySlotIcon();

	/** Name for display, falling back to the row name. */
	static FString GetDisplayName(FName ItemId);

private:

	static void EnsureLoaded();

	static TArray<FMyBondageLifeRestraintItem> Items;
	static bool bLoaded;
};
