// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "Core/MyBondageLifeBodyProfile.h"
#include "MyBondageLifeCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputAction;
class APlayerState;
class AMyBondageLifeSeatBase;
class AMyBondageLifeFurnitureBase;
class UCableComponent;
struct FInputActionValue;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

/** Raised before/after rebuilding the character's visual meshes. */
DECLARE_MULTICAST_DELEGATE(FMyBondageLifeCharacterVisualRefresh);

/**
 *  A simple player-controllable third person character
 *  Implements a controllable orbiting camera
 */
UCLASS(abstract)
class AMyBondageLifeCharacter : public ACharacter
{
	GENERATED_BODY()

	/** Camera boom positioning the camera behind the character */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	USpringArmComponent* CameraBoom;

	/** Follow camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FollowCamera;

	/** 蒙眼：近距离可见、远处全黑的深度遮罩材质实例。 */
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> BlindDepthMID;
	bool bBlindDepthAdded = false;

	/** 蒙眼时的本地浓雾（客户端本地生成，不参与同步）。 */
	TWeakObjectPtr<class AExponentialHeightFog> BlindFogActor;

	/**
	 *  Character display name. Replicated so a server-provided name would reach
	 *  every client; for now it keeps its default placeholder.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Identity", meta = (AllowPrivateAccess = "true"))
	FText CharacterName;

	/** Character class (1-4). Replicated so others can inspect this character. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Identity", meta = (AllowPrivateAccess = "true"))
	int32 CharacterClass = 1;

	/** Account creation time (seconds since 1970, UTC), also replicated. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Identity", meta = (AllowPrivateAccess = "true"))
	int64 CreatedAtUnix = 0;

	/**
	 *  Body height multiplier (0.9 / 1.0 / 1.1). Replicated so every client scales
	 *  this character the same way; the server only stores the ratio.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_HeightScale, Category = "Identity", meta = (AllowPrivateAccess = "true"))
	float HeightScale = 1.0f;

	/** Server-computed mesh transform, replicated verbatim so every client matches. */
	UPROPERTY(ReplicatedUsing = OnRep_MeshPlacement, BlueprintReadOnly, Category="Identity", meta = (AllowPrivateAccess = "true"))
	FVector ReplicatedMeshRelativeLocation = FVector::ZeroVector;

	UPROPERTY(Replicated, BlueprintReadOnly, Category="Identity", meta = (AllowPrivateAccess = "true"))
	FVector ReplicatedMeshScale = FVector::OneVector;

	UFUNCTION()
	void OnRep_MeshPlacement();

	/** Hair style ID from DT_Hair (1 based). Replicated so others see the same hair. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_HairIndex, Category = "Identity", meta = (AllowPrivateAccess = "true"))
	int32 HairIndex = 1;

	/**
	 *  Temporary test pose: while true the character plays the restraint sequence
	 *  instead of the locomotion AnimBP, so the shoulders (clavicles) follow it.
	 */
	UPROPERTY(ReplicatedUsing = OnRep_RestraintPose, BlueprintReadOnly, Category = "Animation", meta = (AllowPrivateAccess = "true"))
	bool bRestraintPoseActive = false;

public:
	/** True when the character's current pose applies the outfit's heel offset. */
	UPROPERTY(BlueprintReadOnly, Category = "Animation", meta = (DisplayName = "InHeel"))
	bool InHeel = false;

	/** 家具互动：临时忽略这些拘束槽位。 */
	UFUNCTION(BlueprintCallable, Category = "Restraint")
	void SetFurnitureIgnoredRestraintSlots(const TArray<uint8>& Slots) { SetIgnoredRestraintSlots(Slots); }
	void SetFurnitureIgnoreHeelPublic(bool bIgnore) { SetFurnitureIgnoreHeel(bIgnore); }

	/** UI/控制器用：设置妆容编号。 */
	void SetMakeupIndexPublic(int32 NewMakeupIndex) { SetMakeupIndex(NewMakeupIndex); }
	void SetEyeIndexPublic(int32 NewEyeIndex) { SetEyeIndex(NewEyeIndex); }

	/** 身体比例（0=小,1=正常,2=大,3=超大），通过动画蓝图 Scale Bone 生效。 */
	UPROPERTY(ReplicatedUsing = OnRep_BodyProportions)
	int32 BreastIndex = 1;
	UPROPERTY(ReplicatedUsing = OnRep_BodyProportions)
	int32 WaistIndex = 1;
	UPROPERTY(ReplicatedUsing = OnRep_BodyProportions)
	int32 ThighIndex = 1;
	/** 肩宽：0=正常，1=小号（仅两档）。 */
	UPROPERTY(ReplicatedUsing = OnRep_BodyProportions)
	int32 ShoulderIndex = 0;

	UPROPERTY(ReplicatedUsing = OnRep_BodyProportions)
	int32 ButtIndex = 1;

	UPROPERTY(ReplicatedUsing = OnRep_PoseTypes, BlueprintReadOnly, Category="Body")
	int32 IdlePoseType = 0;

	UPROPERTY(ReplicatedUsing = OnRep_PoseTypes, BlueprintReadOnly, Category="Body")
	int32 WalkPoseType = 0;

	UFUNCTION() void OnRep_PoseTypes();
	void SetPoseTypes(int32 InIdlePose, int32 InWalkPose);
	UFUNCTION(Server, Reliable) void ServerSetPoseTypes(int32 InIdlePose, int32 InWalkPose);

	UFUNCTION() void OnRep_BodyProportions();

	void SetButtIndex(int32 NewIndex);
	UFUNCTION(Server, Reliable)
	void ServerSetButtIndex(int32 NewIndex);

	/** 肤色编号（DT_SkinColor.ID），替换材质 SkinBase 贴图。 */
	UPROPERTY(ReplicatedUsing = OnRep_SkinColorIndex)
	int32 SkinColorIndex = 1;

	UFUNCTION() void OnRep_SkinColorIndex();
	void ApplySkinColor();
	void SetSkinColorIndex(int32 NewIndex);
	void SetSkinColorIndexPublic(int32 NewIndex) { SetSkinColorIndex(NewIndex); }
	void ApplyBodyProportions();
	UFUNCTION(BlueprintCallable, Category = "Appearance")
	/** NewShoulder < 0 表示"保持当前肩宽不变"，兼容蓝图里旧的 3 参数调用。 */
	void SetBodyProportions(int32 NewBreast, int32 NewWaist, int32 NewThigh, int32 NewShoulder = -1);
	void SetBodyProportionsPublic(int32 B, int32 W, int32 T, int32 S = -1) { SetBodyProportions(B, W, T, S); }

	UFUNCTION(BlueprintCallable, Category = "Body")
	void SetShoulderIndexPublic(int32 S) { SetBodyProportions(BreastIndex, WaistIndex, ThighIndex, S); }

	/** 客户端把账号里的身体比例交给服务端，避免服务端默认值把客户端设置覆盖掉。 */
	UFUNCTION(Server, Reliable)
	void ServerSetBodyProportions(int32 NewBreast, int32 NewWaist, int32 NewThigh, int32 NewShoulder);

	/** AnimBP 用：按骨骼名返回身体比例缩放（Scale Bone 节点的 Scale 输入）。 */
	UFUNCTION(BlueprintPure, Category = "Appearance", meta = (BlueprintThreadSafe))
	static FVector GetBodyBoneScale(FName BoneName, int32 InBreastIndex, int32 InWaistIndex, int32 InThighIndex, int32 InShoulderIndex = 0);

	/** UI 用：材质默认颜色。 */
	FString GetOutfitDefaultColorHexForUI(int32 Slot, int32 Channel) const { return GetOutfitDefaultColorHex(Slot, Channel); }

	UFUNCTION(BlueprintCallable, Category = "Color")
	void ClearOutfitColorsForUI(int32 Slot);
	UFUNCTION(BlueprintCallable, Category = "Color")
	void ClearRestraintColorsForUI(int32 Slot);

	/** UI 用：当前实际应用的染色（角色复制数据）。 */
	FString GetAppliedOutfitColorHexForUI(int32 Slot, int32 Channel) const
	{
		const int32 Index = Slot * 3 + (Channel - 1);
		return OutfitColorHex.IsValidIndex(Index) ? OutfitColorHex[Index] : FString();
	}

	FString GetAppliedRestraintColorHexForUI(int32 Slot, int32 Channel) const
	{
		const TMap<int32, FString>* Channels = RestraintColorHex.Find(Slot);
		return (Channels && Channels->Contains(Channel)) ? Channels->FindRef(Channel) : FString();
	}
	FString GetRestraintDefaultColorHexForUI(int32 Slot, int32 Channel) const { return GetRestraintDefaultColorHex(Slot, Channel); }

	/** 指定拘束槽当前穿戴的道具 Id；没有则 NAME_None。 */
	FName GetRestraintItemIdForSlot(int32 Slot) const;

	/** 当前穿戴拘束的槽位列表（与 RestraintItemIds 平行）。 */
	const TArray<int32>& GetWornRestraintSlots() const { return RestraintSlots; }

	/** 是否穿着指定拘束（不限槽位）。 */
	bool IsRestraintItemWorn(FName ItemId) const;

protected:

	/** Jump Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* JumpAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* MoveAction;

	/** Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* LookAction;

	/** Mouse Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* MouseLookAction;

public:

	/** Constructor */
	AMyBondageLifeCharacter();	

	/** World position the nameplate is drawn at: a bit above the head. */
	UFUNCTION(BlueprintPure, Category="Nameplate")
	FVector GetNameplateLocation() const;

	/** Text drawn on the nameplate: "角色名 <account>" until the server provides names. */
	UFUNCTION(BlueprintPure, Category="Nameplate")
	FString GetNameplateText() const;

	/** Display name of this character (placeholder until the server supplies one). */
	UFUNCTION(BlueprintPure, Category="Identity")
	FText GetCharacterName() const { return CharacterName; }

	/** Server-side hook for the real character name once the backend exists. */
	UFUNCTION(BlueprintCallable, Category="Identity")
	void SetCharacterName(const FText& InCharacterName);

	UFUNCTION(BlueprintPure, Category="Identity")
	int32 GetCharacterClass() const { return CharacterClass; }

	UFUNCTION(BlueprintPure, Category="Identity")
	int64 GetCreatedAtUnix() const { return CreatedAtUnix; }

	/** Applies name, class, account creation time, body height and hair in one call. */
	void SetCharacterIdentity(const FText& InCharacterName, int32 InCharacterClass, int64 InCreatedAtUnix, float InHeightScale, int32 InHairIndex);

	/** Current body height multiplier (0.9 / 1.0 / 1.1). */
	UFUNCTION(BlueprintPure, Category="Identity")
	float GetHeightScale() const { return HeightScale; }

	/** Hair style ID currently worn. */
	UFUNCTION(BlueprintPure, Category="Identity")
	int32 GetHairIndex() const { return HairIndex; }

	/** Rebuilds the hair mesh from DT_Hair and attaches it to the body. */
	UFUNCTION(BlueprintCallable, Category="Identity")
	void ApplyHairStyle();

	/** Server side setter; clients receive the arrays through replication. */
	UFUNCTION(BlueprintCallable, Category="Restraint")
	void SetRestraints(const TArray<int32>& InSlots, const TArray<FName>& InItems);

	/** 每个已穿戴拘束的当前档位（与 RestraintSlots / RestraintItemIds 平行）。 */
	UFUNCTION(BlueprintCallable, Category="Restraint")
	void SetRestraintGears(const TArray<int32>& InGears);

	/** 每个已穿戴拘束的开关机状态（1=开机，0=关机；与 RestraintSlots / RestraintItemIds 平行）。 */
	UFUNCTION(BlueprintCallable, Category="Restraint")
	void SetRestraintOnStates(const TArray<uint8>& InStates);

	/** 衣物：槽位与道具 id（并行数组）。 */
	UFUNCTION(BlueprintCallable, Category="Outfit")
	void SetOutfits(const TArray<int32>& InSlots, const TArray<FName>& InItems);

	/** Fired immediately before outfit/restraint meshes start being rebuilt. */
	FMyBondageLifeCharacterVisualRefresh OnVisualRefreshStarted;

	/** Fired after all rebuilt outfit/restraint meshes have been applied. */
	FMyBondageLifeCharacterVisualRefresh OnVisualRefreshFinished;

	/** 每个槽位 3 个通道的 #RRGGBB（与 OutfitItemIds 对应，3 个一组）。 */
	UFUNCTION(BlueprintCallable, Category="Outfit")
	void SetOutfitColors(const TArray<FString>& InColors);

	void ApplyOutfitColors();

	/** 当前穿着的衣物件数（用于 UI 空数据保护）。 */
	UFUNCTION(BlueprintPure, Category = "Outfit")
	int32 GetWornOutfitCount() const { return OutfitItemIds.Num(); }

	// ---------------------------------------------------------------- hand item
	UFUNCTION(BlueprintCallable, Category="HandItem")
	void SetHandItem(FName InItemId);

	UFUNCTION(BlueprintPure, Category="HandItem")
	FName GetHandItemId() const { return HandItemId; }

	UFUNCTION(Server, Reliable)
	void ServerPlayHandItemAction(AMyBondageLifeCharacter* Target, int32 InteractionType);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastPlayHandItemAction(const FString& MontagePath, int32 InteractionType, float MontageLength, AMyBondageLifeCharacter* Target);

	// ---------------------------------------------------------------- sitting
	UFUNCTION(Server, Reliable)
	void ServerSitOnSeat(AMyBondageLifeSeatBase* Seat);

	UFUNCTION(Server, Reliable)
	void ServerStandUp();

	// ---------------------------------------------------------------- emote
	UFUNCTION(BlueprintCallable, Category="Emote")
	void PlayEmote(class UAnimMontage* Montage, bool bIgnoreHeel = false, const FString& SoundPath = FString());

	UFUNCTION(BlueprintCallable, Category="Emote")
	void StopEmote();

	/** 动画蓝图 EmoteAnmi 开关（表情播放期间为 true）。 */
	void SetEmoteAnimFlag(bool bActive);
	void ApplyEmoteAnimFlag();
	bool bEmoteAnimFlag = false;
	int32 EmoteAnimFlagRetries = 0;

	/** 表情音效（循环播放，直到表情结束）。 */
	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> EmoteAudioComponent;
	bool bEmoteSoundWanted = false;
	void StartEmoteSound(const FString& SoundPath);
	void StopEmoteSound();
	UFUNCTION()
	void HandleEmoteSoundFinished();

	UFUNCTION(Server, Reliable)
	void ServerPlayEmote(const FString& MontagePath, bool bIgnoreHeel, const FString& SoundPath);

	void SetRoomActionAnimation(bool bKneel, bool bActive);
	UFUNCTION(Server, Reliable)
	void ServerSetRoomActionAnimation(bool bKneel, bool bActive);
	UFUNCTION()
	void OnRep_RoomActionAnimation();
	UPROPERTY(ReplicatedUsing = OnRep_RoomActionAnimation)
	uint8 RoomActionAnimationFlags = 0;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> RoomActionMontage;

	UFUNCTION(NetMulticast, Reliable)
	void MulticastPlayEmote(const FString& MontagePath, bool bIgnoreHeel, const FString& SoundPath);

	/** 表情播放期间忽略高跟鞋 FeetOffset（由表情表的 IgnoreHeel 决定）。 */
	UPROPERTY(ReplicatedUsing = OnRep_EmoteIgnoreHeel)
	bool bEmoteIgnoreHeel = false;
	UFUNCTION() void OnRep_EmoteIgnoreHeel();

	UFUNCTION(NetMulticast, Reliable)
	void MulticastSystemMessage(const FString& Text);

	UFUNCTION(Server, Reliable)
	void ServerAnnounceSystemMessage(const FString& Text);

	UFUNCTION(BlueprintPure, Category="Emote")
	bool IsEmotePlaying() const { return CurrentEmote != nullptr; }

	UPROPERTY(Transient)
	TObjectPtr<class UAnimMontage> CurrentEmote;

	UFUNCTION(BlueprintPure, Category="Sitting")
	bool IsSitting() const { return bSitting; }

	void ApplySitting();

	UFUNCTION(Client, Reliable)
	void ClientMoveToSeatExit(FVector Location);

	/** 拘束染色：按槽位/通道应用到拘束网格材质。 */
	UFUNCTION(BlueprintCallable, Category="Restraint")
	void SetRestraintColorChannel(int32 Slot, int32 Channel, const FString& HexColor);

	void ApplyRestraintColors();

	/** 远端同步用：槽位×3 的扁平颜色数组（空串=未染色）。 */
	UFUNCTION(BlueprintCallable, Category="Restraint")
	void SetRestraintColors(const TArray<FString>& Colors);

	UPROPERTY(ReplicatedUsing = OnRep_RestraintColors)
	TArray<FString> RestraintColorArray;

	UFUNCTION()
	void OnRep_RestraintColors();

	TMap<int32, TMap<int32, FString>> RestraintColorHex;

	UPROPERTY(ReplicatedUsing = OnRep_Sitting)
	float SittingOffset = 0.0f;

	UPROPERTY(ReplicatedUsing = OnRep_Sitting, BlueprintReadOnly, Category="Sitting")
	bool bSitting = false;

	UPROPERTY(ReplicatedUsing = OnRep_Sitting)
	FVector SittingLocation = FVector::ZeroVector;

	UPROPERTY(ReplicatedUsing = OnRep_Sitting)
	FRotator SittingRotation = FRotator::ZeroRotator;

	UFUNCTION()
	void OnRep_Sitting();


	/** 当前坐着的椅子（用于占座判定）。 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category="Sitting")
	TObjectPtr<AActor> OccupiedSeat;

	UPROPERTY(Replicated)
	FName OccupiedSeatPoint;

	FName GetOccupiedSeatPoint() const { return OccupiedSeatPoint; }

	UFUNCTION(BlueprintPure, Category="Sitting")
	AActor* GetOccupiedSeat() const { return OccupiedSeat; }
	/** 设置某槽位某通道的颜色（空字符串=清除）。 */
	UFUNCTION(BlueprintCallable, Category="Outfit")
	void SetOutfitColorChannel(int32 Slot, int32 Channel, const FString& HexColor);

	/** 账号名（复制到其他客户端，用来拉取该玩家的衣物）。 */
	UFUNCTION(Server, Reliable)
	void ServerSetAccountName(const FString& InAccount);

	UFUNCTION(BlueprintPure, Category="Identity")
	FString GetAccountName() const;

	/** 直接写账号名（服务端/本地都可用，用于好友衣柜匹配）。 */
	void SetAccountNameFree(const FString& InAccount) { AccountName = InAccount; }

	UPROPERTY(Replicated, BlueprintReadOnly, Category="Identity")
	FString AccountName;

	/** Rebuilds the worn meshes, the derived flags and the pose montage. */
	UFUNCTION(BlueprintCallable, Category="Restraint")
	void ApplyRestraints();

	/** Public mirror of the restraint state (used by other widgets). */
	UFUNCTION(BlueprintPure, Category="Restraint")
	bool IsArmsRestrained() const { return bRestraintArm; }

	//~ Animation -----------------------------------------------------------

	/** Enables or disables the temporary restraint pose. */
	UFUNCTION(BlueprintCallable, Category="Animation")
	void SetRestraintPose(bool bActive);

	UFUNCTION(BlueprintPure, Category="Animation")
	bool IsRestraintPoseActive() const { return bRestraintPoseActive; }

	/** Switches the mesh to the copied AnimBP (ABP_Unarmed_Restraint). */
	UFUNCTION(BlueprintCallable, Category="Animation")
	void ApplyAnimBlueprintOverride();

	/** Runs the pose animation, or hands control back to the AnimBP. */
	void RefreshRestraintPose();

	/** Rescales the mesh and capsule to match HeightScale. */
	UFUNCTION(BlueprintCallable, Category="Identity")
	void ApplyHeightScale();
	void ConfigureLedgeSupport();
	void ReleaseUnsupportedIdleLedge(float DeltaSeconds);
	float IdleLedgeCheckCountdown = 0.0f;
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
	friend class FMyBondageLifeLedgeSupportTest;
#endif

	/** Captures the unscaled mesh/capsule reference exactly once (constructor). */
	void CaptureBasePose();

	bool bBasePoseCaptured = false;

	/** Temporary switch: turn height scaling off so every pawn renders at 1.0. */
	UPROPERTY(EditDefaultsOnly, Category="Identity")
	bool bHeightScalingDisabled = true;

	/** Per-preset Z correction (heightScale -> cm). Tuned from in-game measurements. */
	UPROPERTY(EditDefaultsOnly, Category="Identity")
	TMap<float, float> HeightZOffsets;

public:

	UFUNCTION(BlueprintPure, Category="Restraint")
	bool GetGagActive() const { return bRestraintInGag; }

	/** 宠物状态（任意拘束 InPetMode 为 true）。 */
	UFUNCTION(BlueprintPure, Category = "Pet")
	bool IsPetModeActive() const { return bInPetMode; }

	/** 当前身上生效拘束的 Elec 总和（0 表示不会触发电击）。 */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	float GetRestraintElecTotal() const { return RestraintElecTotal; }

	/** 是否有任意一件开机、当前三档、且电击频率大于 0 的电击玩具在运行。 */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	bool HasRunningGearThreeElectricToy() const;

	/** Server-only: 强制触发电击，无视当前 Elec 总和（用于电击按钮/三档惩罚）。 */
	void ForceElectricShock();

	/** 电击导致的停止移动状态（复制的服务器状态）。 */
	UFUNCTION(BlueprintPure, Category = "Restraint")
	bool IsElectricStunned() const { return bElectricStunned; }

	/** 聊天发言触发堵嘴音效（OOC 也触发）；服务器执行并广播，同一角色至少 5 秒冷却。 */
	void TryPlayGaggedChatSound();
	/** 开始挣扎 QTE 时由本地客户端请求，服务器播放一次堵嘴音效（不受聊天冷却限制）。 */
	UFUNCTION(Server, Reliable)
	void ServerPlayGagSoundForStruggle();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayGagSound(FVector Location);

protected:
	bool CanPlayGagSound() const;
	/** Server time of the last chat-triggered gag sound (cooldown). */
	float LastGagChatSoundTime = -1000.0f;

	UPROPERTY(Transient)
	TObjectPtr<class USoundBase> GagSoundCue;

public:

	/**
	 *  当前嘴部拘束对应的混淆档位（Garbler 的 id，如 "BallGag"）。
	 *  没戴 / 没配 GagType 时：没戴返回 None，配了旧数据则回退到默认口球档位。
	 */
	UFUNCTION(BlueprintPure, Category="Restraint")
	FName GetGagProfileId() const;

	/** 耳罩：返回当前生效的听觉混淆档位（优先级见实现）。 */
	FName GetHearingGagProfileId() const;

	UFUNCTION(BlueprintPure, Category="Restraint")
	bool GetArmActive() const { return bRestraintArm; }

	UFUNCTION(BlueprintPure, Category="Restraint")
	bool GetLegActive() const { return bRestraintLeg; }

	UFUNCTION(BlueprintPure, Category="Restraint")
	bool GetCantMoveActive() const { return bCantMove; }

	UFUNCTION(BlueprintPure, Category="Restraint")
	bool GetBlindActive() const { return bRestraintBlind; }

	/** Whether an active restraint is blocking this character's ears. */
	bool HasEarOcclusion() const { return bRestraintEarOccluded; }

	UFUNCTION(BlueprintPure, Category="Restraint")
	int32 GetBlindLevel() const { return bRestraintBlind ? RestraintBlindLevel : 0; }

protected:

	UFUNCTION(BlueprintPure, Category="Restraint")
	bool IsRestraintArmActivePublic() const { return bRestraintArm; }

	UFUNCTION(BlueprintPure, Category="Restraint")
	bool IsRestraintLegActivePublic() const { return bRestraintLeg; }

	UFUNCTION(BlueprintPure, Category="Restraint")
	bool IsRestraintCantMoveActivePublic() const { return bCantMove; }

protected:
	UFUNCTION(BlueprintPure, Category="Restraint")
	bool IsRestraintGagActive() const { return bRestraintInGag; }


	/** Re-applied on clients whenever the replicated height changes. */
	UFUNCTION()
	void OnRep_HeightScale();

	/** Picks idle / walk / run from the current speed and plays it in single-node mode. */
	void UpdateLocomotionAnimation();

	/** Plays / stops the head-only (gag) montage. */
	void RefreshGagPose();
	void SetInGagAnimFlag(bool bActive);
	void ApplyInGagAnimFlag();

	/** Re-applied on clients whenever the replicated hair changes. */
	UFUNCTION()
	void OnRep_HairIndex();

	/** Extra skeletal mesh worn on the head, created on demand. */
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> HairComponent;

	/** Re-applied on clients whenever the replicated pose state flips. */
	UFUNCTION()
	void OnRep_RestraintPose();

	//~ Restraints ---------------------------------------------------------

	UFUNCTION(BlueprintPure, Category="Restraint")
	bool IsRestraintArmActive() const { return bRestraintArm; }

	UFUNCTION(BlueprintPure, Category="Restraint")
	bool IsRestraintLegActive() const { return bRestraintLeg; }

	UFUNCTION(BlueprintPure, Category="Restraint")
	bool IsCantMoveActive() const { return bCantMove; }

	UFUNCTION(BlueprintPure, Category = "Pet")
	bool IsInPetModeActive() const { return bInPetMode; }

	/** 宠物状态变化（进入/退出），蓝图可在这里切换 AnimBP 姿态。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Pet")
	void OnPetModeChanged(bool bPetMode);

	UFUNCTION()
	void OnRep_Restraints();

	UFUNCTION()
	void OnRep_Outfits();

	UFUNCTION()
	void OnRep_HandItem();

	void ApplyHandItem();
	void SetInHandItemAnimFlag(bool bActive);
	void ApplyInHandItemAnimFlag();
	void RefreshHandItemHoldAnimation();
	void UpdateEmojiFaceAnimation(float DeltaSeconds);
	UAnimMontage* FindDesiredEmojiFaceMontage();
	void StartEmojiFaceMontage(UAnimMontage* FaceMontage);
	void StopEmojiFaceMontage();
	void ApplyHandItemInteractionType(int32 Type);
	void ResetHandItemInteractionType();
	void SetHandItemInteractionType(int32 Type, float Duration);

	/** 重建衣物网格并按 FeetOffset 调整胶囊。 */
	void ApplyOutfits();

	/** Slot index per equipped item (parallel to RestraintItemIds). */
	UPROPERTY(ReplicatedUsing = OnRep_Restraints, BlueprintReadOnly, Category="Restraint", meta = (AllowPrivateAccess = "true"))
	TArray<int32> RestraintSlots;

	/** Current gear system index (1..3) per equipped item (parallel to RestraintItemIds). */
	UPROPERTY(ReplicatedUsing = OnRep_Restraints, BlueprintReadOnly, Category="Restraint", meta = (AllowPrivateAccess = "true"))
	TArray<int32> RestraintGears;

	/** Power state per equipped item (1 = on, 0 = off). Missing entries default to on. */
	UPROPERTY(ReplicatedUsing = OnRep_Restraints, BlueprintReadOnly, Category="Restraint", meta = (AllowPrivateAccess = "true"))
	TArray<uint8> RestraintOnStates;

	/** 家具互动期间临时失效的拘束槽位。 */
	UPROPERTY(ReplicatedUsing = OnRep_IgnoredRestraintSlots)
	TArray<uint8> IgnoredRestraintSlots;

	UFUNCTION() void OnRep_IgnoredRestraintSlots();
	UFUNCTION(Server, Reliable) void ServerSetIgnoredRestraintSlots(const TArray<uint8>& Slots);
	void SetIgnoredRestraintSlots(const TArray<uint8>& Slots);
	bool IsRestraintSlotIgnored(int32 Slot) const;

	/** 腿部拘束类型（Enum_LegBoundType），传给动画蓝图。 */
	UPROPERTY(ReplicatedUsing = OnRep_LegBoundType)
	uint8 LegBoundType = 0;

	UFUNCTION() void OnRep_LegBoundType();
	void ApplyLegBoundType();

	/** 妆容编号（DT_Makeup.ID）。 */
	UPROPERTY(ReplicatedUsing = OnRep_MakeupIndex)
	int32 MakeupIndex = 1;

	UFUNCTION() void OnRep_MakeupIndex();
	void ApplyMakeup();

	UFUNCTION(BlueprintCallable, Category = "Appearance")
	void SetMakeupIndex(int32 NewMakeupIndex);

	/** 眼睛编号（DT_Eye.ID）。 */
	UPROPERTY(ReplicatedUsing = OnRep_EyeIndex)
	int32 EyeIndex = 1;

	UFUNCTION() void OnRep_EyeIndex();
	void ApplyEye();
	void SetEyeIndex(int32 NewEyeIndex);

	/** DT_Restraint row names of the equipped items. */
	UPROPERTY(ReplicatedUsing = OnRep_Restraints, BlueprintReadOnly, Category="Restraint", meta = (AllowPrivateAccess = "true"))
	TArray<FName> RestraintItemIds;

	UPROPERTY(Replicated, BlueprintReadOnly, Category="Restraint", meta = (AllowPrivateAccess = "true"))
	bool bRestraintArm = false;

	UPROPERTY(ReplicatedUsing = OnRep_Restraints, BlueprintReadOnly, Category="Restraint")
	bool bRestraintInGag = false;

	UPROPERTY(ReplicatedUsing = OnRep_Outfits, BlueprintReadOnly, Category="Outfit", meta = (AllowPrivateAccess = "true"))
	TArray<int32> OutfitSlots;

	UPROPERTY(ReplicatedUsing = OnRep_Outfits, BlueprintReadOnly, Category="Outfit", meta = (AllowPrivateAccess = "true"))
	TArray<FName> OutfitItemIds;

	/** 当前穿着的衣物是否要求隐藏头发（HideBodyParts 里含 hair）。 */
	bool bHairHiddenByOutfit = false;

	UPROPERTY(ReplicatedUsing = OnRep_Outfits, BlueprintReadOnly, Category="Outfit", meta = (AllowPrivateAccess = "true"))
	TArray<FString> OutfitColorHex;

	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<class USkeletalMeshComponent>> OutfitComponents;

	UPROPERTY(ReplicatedUsing = OnRep_HandItem, BlueprintReadOnly, Category="HandItem", meta = (AllowPrivateAccess = "true"))
	FName HandItemId;

	UPROPERTY(Transient)
	TObjectPtr<class USkeletalMeshComponent> HandItemComponent;

	UPROPERTY(Transient)
	TObjectPtr<class UAnimMontage> HandItemHoldMontage;

	UPROPERTY(Transient)
	TObjectPtr<class UAnimMontage> CurrentEmojiFaceMontage;
	float EmojiFaceCheckAccumulator = 0.0f;

	int32 HandItemInteractionType = 0;
	bool bHandItemInteractionApplied = false;
	bool bHandItemInteractionPropertyWarned = false;
	bool bInHandItemAnimFlag = false;
	int32 InHandItemAnimFlagRetries = 0;
	FTimerHandle HandItemInteractionResetTimer;
	float LastHandItemActionTime = -1000.0f;

	UPROPERTY(ReplicatedUsing = OnRep_Restraints, BlueprintReadOnly, Category="Restraint")
	bool bRestraintBlind = false;
	bool bRestraintEarOccluded = false;

	UPROPERTY(ReplicatedUsing = OnRep_Restraints, BlueprintReadOnly, Category="Restraint")
	int32 RestraintBlindLevel = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category="Restraint", meta = (AllowPrivateAccess = "true"))
	bool bRestraintLeg = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category="Restraint", meta = (AllowPrivateAccess = "true"))
	bool bCantMove = false;

	/** 电击强制停止移动 2 秒。服务器在电击触发时置 true，2 秒后清除；客户端据此外观/输入同步。 */
	UPROPERTY(ReplicatedUsing = OnRep_ElectricStunned, BlueprintReadOnly, Category="Restraint", meta = (AllowPrivateAccess = "true"))
	bool bElectricStunned = false;

	UFUNCTION()
	void OnRep_ElectricStunned();

	UPROPERTY(ReplicatedUsing = OnRep_InPetMode, BlueprintReadOnly, Category="Restraint", meta = (AllowPrivateAccess = "true"))
	bool bInPetMode = false;

	/** 家具交互期间忽略衣物高跟鞋偏移。 */
	UPROPERTY(ReplicatedUsing = OnRep_FurnitureIgnoreHeel)
	bool bFurnitureIgnoreHeel = false;
	void SetFurnitureIgnoreHeel(bool bIgnore);
	UFUNCTION() void OnRep_FurnitureIgnoreHeel();

	UFUNCTION()
	void OnRep_InPetMode();

	/** 宠物状态：摄像机弹簧臂固定下调 50。 */
	void ApplyPetCameraOffset();
	FVector DefaultCameraBoomLocation = FVector::ZeroVector;
	bool bCameraBoomBaseCached = false;

	UPROPERTY(Transient)
	TObjectPtr<class UAnimMontage> ActiveGagAnmi;

	bool bInGagAnimFlag = false;
	int32 InGagAnimFlagRetries = 0;

	UPROPERTY(Transient)
	TObjectPtr<class UAnimMontage> PlayingPoseAnmi;

	UPROPERTY(Transient)
	TObjectPtr<class UAnimMontage> PlayingGagAnmi;

	/** Montage driven by the equipped items (lowest slot wins). */
	UPROPERTY(Transient)
	TObjectPtr<class UAnimMontage> ActiveUpAnmi;

	/** Spawned components for the worn restraint meshes. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> RestraintComponents;

	/** 拘束槽位 -> 网格组件（染色按槽位区分）。 */
	TMap<int32, TObjectPtr<USkeletalMeshComponent>> RestraintComponentsBySlot;

	/** 读取某槽位材质上 ColorN 的默认值（用于调色板初值）。 */
	UFUNCTION(BlueprintPure, Category = "Color")
	FString GetOutfitDefaultColorHex(int32 Slot, int32 Channel) const;

	UFUNCTION(BlueprintPure, Category = "Color")
	FString GetRestraintDefaultColorHex(int32 Slot, int32 Channel) const;

	/** AnimBP used instead of the one assigned on the blueprint mesh. */
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	FSoftClassPath AnimBlueprintOverridePath;

	/** Montage played through the AnimBP slot while the pose is active. */
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	FSoftObjectPath RestraintMontagePath;

	/** Locomotion clips from /Game/Characters/Animation/Normal. */
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	FSoftObjectPath IdleSequencePath;

	UPROPERTY(EditDefaultsOnly, Category="Animation")
	FSoftObjectPath WalkSequencePath;

	UPROPERTY(EditDefaultsOnly, Category="Animation")
	FSoftObjectPath RunSequencePath;

	/** Sequence currently playing in single-node mode. */
	UPROPERTY(Transient)
	TObjectPtr<class UAnimSequence> CurrentLocomotionSequence;

	/** Unscaled reference sizes captured on BeginPlay. */
	float BaseCapsuleHalfHeight = 0.0f;
	float BaseCapsuleRadius = 0.0f;
	FVector BaseMeshRelativeLocation = FVector::ZeroVector;
	FVector BaseMeshScale = FVector::OneVector;

protected:

	/** Initialize input action bindings */
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void PostInitializeComponents() override;

	virtual void Tick(float DeltaSeconds) override;
	virtual void OnRep_ReplicatedMovement() override;

	void KeepSeatFacing();
	TOptional<ENetworkSmoothingMode> SeatPreviousSmoothingMode;

	/** Replicates CharacterName so every client sees the same name. */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:

	/** Called for movement input */
	void Move(const FInputActionValue& Value);

	/** Called for looking input */
	void Look(const FInputActionValue& Value);

	//~ Walk / run -----------------------------------------------------------

	/** Shift pressed: switch to the running pace. */
	void StartRunning();

	/** Shift released: back to walking. */
	void StopRunning();

	/** Applies the running flag locally and tells the server about it. */
	void SetRunning(bool bNewRunning);

	/** Writes the matching max walk speed into the movement component. */
	void ApplyMoveSpeed();

	/** Restraint-driven movement limits: legs force walking, CantMove blocks movement. */
	void ApplyRestraintMovementLimits();

	/** Server-only: schedule/refresh the Elec shock timer from the current worn restraints. */
	void RefreshElectricShockTimer();

	/** Server-only: apply one electric shock (stun, struggle interrupt, sound and montage). */
	void TriggerElectricShock();

	/** Shared server-side electric shock implementation. */
	void ApplyElectricShock();

	/** Server-only: clear the 2 second electric stun. */
	void EndElectricShock();

	UFUNCTION(NetMulticast, Reliable)
	void MulticastElectricShock(bool bSkipMontage);

	/** 眼罩：按 BlindLevel 平滑收紧视野（仅本人可见）。 */
	void ApplyBlindEffect(float InDeltaTime);

	/** 性欲值屏幕效果等级：0 < 40%，1 >= 40%，2 >= 70%（本地玩家）。 */
public:
	void SetLibidoScreenLevel(int32 InLevel);
	void SetLibidoGasping(bool bEnabled);

	private:
	bool bLibidoGasping = false;
	FTimerHandle LibidoGaspingTimer;

	/** 电击计时相关状态（只在服务器上使用计时器）。 */
	float RestraintElecTotal = 0.0f;
	FTimerHandle ElectricShockTimer;
	FTimerHandle ElectricShockEndTimer;

	/** Electron assets, hard referenced so they cook into packaged builds. */
	UPROPERTY(Transient)
	TObjectPtr<class USoundCue> ElectricShockCue;

	UPROPERTY(Transient)
	TObjectPtr<class UAnimMontage> ElectricShockMontage;

	/** 拘束模型形态键切换（Gear_1 / Gear_2 等）。 */
	void ApplyRestraintGearMorphs();

	/** 周期音效：穿戴的 Sound / SoundPlayCd。只在服务器计时，全部客户端播放。 */
	struct FMyBondageLifeRestraintSoundTimer
	{
		FString SoundPath;
		float Interval = 0.0f;
		float Remaining = 0.0f;
	};
	TArray<FMyBondageLifeRestraintSoundTimer> RestraintSoundTimers;
	void UpdateRestraintSoundTimers(float DeltaSeconds);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastPlayRestraintSound(const FString& SoundPath);

	void ScheduleLibidoGasp();
	void PlayLibidoGasp();

	UPROPERTY()
	TObjectPtr<class UAudioComponent> LibidoGaspingAudio;

	UFUNCTION(Server, Reliable)
	void ServerSetLibidoGasping(bool bEnabled);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastLibidoGasp(bool bPlay);

public:

	// ---- 拘束穿戴流程（服务器权威） ----
	UFUNCTION(Server, Reliable)
	void ServerStartBondage(AMyBondageLifeCharacter* Target, float Duration, bool bSelfTarget, int32 SlotIndex, FName ItemId, const FString& TargetAccount);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastBondageStart(AMyBondageLifeCharacter* Binder, AMyBondageLifeCharacter* Target, float Duration, int32 SlotIndex, FName ItemId, bool bSelfTarget, const FString& BinderName, const FString& TargetName, const FString& TargetAccount);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastBondageEnd(bool bSuccess, bool bResisted, const FString& BinderName, const FString& TargetName, const FString& TargetAccount);

	UFUNCTION(Server, Reliable)
	void ServerCancelBondage();

	void PlayBondageMontage();

	/** 家具交互动画（所有客户端可见）。 */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastPlayFurnitureMontage(UAnimMontage* Montage);

	UFUNCTION(Server, Reliable)
	void ServerPlayFurnitureMontage(UAnimMontage* Montage);

	UFUNCTION(Server, Reliable)
	void ServerStopFurnitureMontage();

	/** 家具交互：切换动画蓝图里的 FullAnmi 布尔。 */
	UFUNCTION(BlueprintCallable, Category = "Furniture")
	void ApplyFullAnmi(bool bEnabled);

	UFUNCTION(Server, Reliable)
	void ServerSetFullAnmi(bool bEnabled);

	UFUNCTION(Server, Reliable)
	void ServerTeleportToFurniture(const FString& FurnitureKey);

	UFUNCTION(Server, Reliable)
	void ServerLeaveFurniture(bool bMoveForwardIfNoExitPoint);
	void ApplyDedicatedFurnitureState(const FString& FurnitureKey);
	const FString& GetOccupiedFurnitureKey() const { return HangingCableFurnitureKey; }

	UFUNCTION(Server, Reliable)
	void ServerSetTractionLeaderAccount(const FString& LeaderAccount);

	const FString& GetTractionLeaderAccount() const { return ReplicatedTractionLeaderAccount; }

private:
	bool UsesDedicatedFurnitureState() const;
	void MoveToFurniture(const FString& FurnitureKey);
	void MoveOutOfFurniture(bool bMoveForwardIfNoExitPoint);
	UFUNCTION(Client, Reliable)
	void ClientLeaveFurnitureAt(FVector Location, FRotator Rotation);

	void FinishFurnitureExit(const FVector& Location, const FRotator& Rotation);

	UPROPERTY(Replicated)
	FString ReplicatedTractionLeaderAccount;

	UPROPERTY(ReplicatedUsing = OnRep_HangingCableFurnitureKey)
	FString HangingCableFurnitureKey;

	UFUNCTION()
	void OnRep_HangingCableFurnitureKey();

	void RefreshHangingCables();
	void RestoreHangingCables();

	struct FHangingCableBinding
	{
		TWeakObjectPtr<UCableComponent> Cable;
		FComponentReference OriginalTarget;
		FName OriginalSocket;
		FVector OriginalEndLocation;
		bool bOriginallyAttached = false;
	};

	TArray<FHangingCableBinding> HangingCableBindings;
	TWeakObjectPtr<AMyBondageLifeFurnitureBase> HangingCableFurniture;
	FTimerHandle HangingCableRefreshTimer;

public:
	UFUNCTION(NetMulticast, Reliable)
	void MulticastSetFullAnmi(bool bEnabled);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastStopFurnitureMontage();

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveFurnitureMontage;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveBondageMontage;

	AMyBondageLifeCharacter* BondageBinder = nullptr;
	bool bBondageInProgress = false;
	FTimerHandle BondageTimer;
	TWeakObjectPtr<AMyBondageLifeCharacter> BondageTarget;
	int32 BondageSlot = -1;
	FName BondageItem;

	UPROPERTY(Replicated)
	FString BondageBinderDisplayName;

	UPROPERTY(Replicated)
	FString BondageTargetDisplayName;

	/** 0 = 无，1 = 40%+，2 = 70%+（仅本地玩家）。 */
	int32 GetLibidoScreenLevel() const { return LibidoScreenLevel; }

protected:

	int32 LibidoScreenLevel = 0;
	float LibidoVisualLevel = 0.0f;
	float LastAppliedBlind = -1.0f;
	float LastAppliedLibido = -1.0f;

	/** 拘束的 HideBodyPart：把对应材质插槽换成透明材质（任一件生效即可）。 */
	void ApplyBodyPartHiding();

	/** 拘束与衣物各自要求隐藏的身体部位（并集生效）。 */
	TSet<FName> RestraintHiddenParts;
	TSet<FName> OutfitHiddenParts;
	/** 每个衣物槽位自己声明的 HideBodyParts（未考虑拘束的 IgnoreOutfitHide）。 */
	TMap<int32, TArray<FName>> OutfitHiddenPartsBySlot;

	/** 衣物 FeetOffset 合计，用于抬高胶囊。 */
	float OutfitFeetOffset = 0.0f;

	float HideReassertAccumulator = 0.0f;

	void RefreshMeshPlacement();
	void UpdateRemoteBreastSprings();
	void PublishPlacementSnapshot(float DeltaSeconds);
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
	friend class FMyBondageLifeFurnitureCableTest;
#endif

	UPROPERTY(ReplicatedUsing = OnRep_PlacementSnapshot)
	FVector_NetQuantize10 PlacementSnapshotLocation = FVector::ZeroVector;

	UPROPERTY(ReplicatedUsing = OnRep_PlacementSnapshot)
	uint32 PlacementSnapshotSerial = 0;

	// 0 = moving, 1 = stationary on the floor, 2 = fixed seat/furniture pose.
	UPROPERTY(ReplicatedUsing = OnRep_PlacementSnapshot)
	uint8 PlacementSnapshotMode = 0;

	UFUNCTION()
	void OnRep_PlacementSnapshot();

	uint32 LastCheckedPlacementSnapshot = 0;
	float PlacementSnapshotCountdown = 0.0f;
	bool bResetRemoteBreastSprings = false;
	TWeakObjectPtr<UAnimInstance> ConfiguredBreastSpringInstance;
	bool bBreastSpringsFixed = false;

	/** 皮肤：把 upbody/leg/hand/feet 换成 Skin_BodyMat，yatoe 换成 Skin_YatoeMat。 */
	void ApplySkin();

	UFUNCTION(BlueprintPure, Category="Skin")
	int32 GetSkinId() const { return SkinId; }

	UPROPERTY(ReplicatedUsing = OnRep_Skin, BlueprintReadOnly, Category="Skin")
	int32 SkinId = 1;

	UPROPERTY()
	TObjectPtr<class UMaterialInterface> EarFaceMaterial;

	UFUNCTION()
	void OnRep_Skin();

public:
	UFUNCTION(Server, Reliable)
	void ServerSetSkin(int32 InSkinId);

	void ApplyBodyPreset(const FMyBondageLifeBodyProfile& Profile);

	UFUNCTION(Server, Reliable)
	void ServerApplyBodyPreset(const FMyBondageLifeBodyProfile& Profile);

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<class UMaterialInterface>> SkinBodyMaterials;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> HiddenBodyMaterial;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<class UMaterialInterface>> OriginalBodyMaterials;

	/** 衣物网格的原始材质（用于 HideBodyPart 在同名材质槽上隐藏/恢复）。 */
	TMap<TObjectPtr<class USkeletalMeshComponent>, TArray<TObjectPtr<class UMaterialInterface>>> OutfitBaseMaterials;

	/** 每件衣物自身声明要隐藏的材质槽（自己的槽不隐藏自己）。 */
	TMap<TObjectPtr<class USkeletalMeshComponent>, TSet<FName>> OutfitComponentHideParts;

	float BlindVisualLevel = 0.0f;


	UFUNCTION(Server, Reliable)
	void ServerSetRunning(bool bNewRunning);

	UFUNCTION()
	void OnRep_Running();

	/** Default pace (no modifier). */
	UPROPERTY(EditAnywhere, Category="Movement")
	float WalkSpeed = 125.0f;

	/** Pace while Shift is held. */
	UPROPERTY(EditAnywhere, Category="Movement")
	float RunSpeed = 300.0f;

	/** Replicated so other clients see the same pace. */
	UPROPERTY(ReplicatedUsing = OnRep_Running, BlueprintReadOnly, Category="Movement", meta = (AllowPrivateAccess = "true"))
	bool bRunning = false;


	/** Mouse wheel: pull the camera in / push it out (0.5x - 1.5x of the default). */
	UFUNCTION(BlueprintCallable, Category="Camera")
	void ZoomIn();

	/** 被牵引时屏蔽玩家 WASD（AddMovementInput 不受影响）。 */
	bool bBlockMoveInput = false;

	/** 高潮：动画蓝图 OnSex=true、镜头拉近、播放单次音效。 */
	UFUNCTION(BlueprintCallable, Category = "Sex")
	void BeginClimax();

	UFUNCTION(BlueprintCallable, Category = "Sex")
	void EndClimax();

	/** 通过服务器广播，让所有客户端都看到高潮动画。 */
	UFUNCTION(Server, Reliable)
	void ServerSetClimax(bool bActive);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastSetClimax(bool bActive);

	void ApplyClimaxAnim(bool bActive);

	bool bClimaxActive = false;
	float ClimaxSavedArmLength = -1.0f;
	float ClimaxLockedArmLength = -1.0f;

	UFUNCTION(BlueprintCallable, Category="Camera")
	void ZoomOut();

	/** Default boom length captured on BeginPlay, used as the zoom reference. */
	float DefaultArmLength = 0.0f;

	/** Boom length the smooth interpolation is heading to. */
	float TargetArmLength = 0.0f;

	/** How far one wheel notch moves the camera. */
	UPROPERTY(EditAnywhere, Category="Camera")
	float ZoomStep = 40.0f;

public:

	/** Handles move inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoMove(float Right, float Forward);

	/** Handles look inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoLook(float Yaw, float Pitch);

	/** Handles jump pressed inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpStart();

	/** Handles jump pressed inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpEnd();

public:

	/** Returns CameraBoom subobject **/
	FORCEINLINE class USpringArmComponent* GetCameraBoom() const { return CameraBoom; }

	/** Returns FollowCamera subobject **/
	FORCEINLINE class UCameraComponent* GetFollowCamera() const { return FollowCamera; }
};
