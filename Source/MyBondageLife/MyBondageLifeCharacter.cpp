// Copyright Epic Games, Inc. All Rights Reserved.

#pragma warning(disable : 4702)
#include "MyBondageLifeCharacter.h"
#include "MyBondageLifeGameMode.h"


#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/ExponentialHeightFog.h"

#include "Core/Garbler/MyBondageLifeGarbler.h"

#include "Core/MyBondageLifeHairCatalog.h"
#include "Core/MyBondageLifeRestraintCatalog.h"
#include "Core/MyBondageLifeOutfitCatalog.h"
#include "Core/MyBondageLifeHandItemCatalog.h"
#include "Core/MyBondageLifeSkinCatalog.h"
#include "Core/Garbler/MyBondageLifeGagTypeMap.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimClassInterface.h"
#include "Animation/Skeleton.h"
#include "BoneControllers/AnimNode_SpringBone.h"
#include "Core/MyBondageLifeFurnitureBase.h"
#include "Core/MyBondageLifeEmoteCatalog.h"
#include "Core/MyBondageLifeEmojiCatalog.h"
#include "EngineUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimNode_StateMachine.h"
#include "Animation/AnimNode_RelevantAssetPlayerBase.h"
#include "Animation/AnimSequence.h"
#include "Engine/LocalPlayer.h"
#include "Camera/CameraComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/CapsuleComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Core/MyBondageLifeSeatBase.h"
#include "Engine/GameInstance.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/SpringArmComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundCue.h"
#include "Animation/AnimInstance.h"
#include "GameFramework/Controller.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "MyBondageLife.h"
#include "MyBondageLifePlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Misc/Paths.h"

#include "Core/MyBondageLifeMakeupCatalog.h"
#include "Core/MyBondageLifeEyeCatalog.h"

#include "Core/MyBondageLifeSkinColorCatalog.h"

namespace
{
	/** Bone the nameplate is anchored to when the skeleton provides it. */
	const FName NameplateAttachBone = TEXT("head");
	const FName EarSkinSlot = TEXT("ear");

	/** Height above the head bone, in centimetres (clears the model's head). */
	constexpr float NameplateHeadOffset = 45.0f;

}

AMyBondageLifeCharacter::AMyBondageLifeCharacter()
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FaceMaterial(
		TEXT("/Game/Characters/Outfit/Makeup/yab_fac_Inst.yab_fac_Inst"));
	EarFaceMaterial = FaceMaterial.Object;

	static ConstructorHelpers::FObjectFinder<USoundBase> GagCueFinder(TEXT("/Game/Sound/Gag/Gag_Cue.Gag_Cue"));
	if (GagCueFinder.Succeeded()) { GagSoundCue = GagCueFinder.Object; }
	static ConstructorHelpers::FObjectFinder<USoundCue> ElectricShockCueFinder(
		TEXT("/Game/Sound/Other/Elec_Cue.Elec_Cue"));
	if (ElectricShockCueFinder.Succeeded()) { ElectricShockCue = ElectricShockCueFinder.Object; }
	static ConstructorHelpers::FObjectFinder<UAnimMontage> ElectricShockMontageFinder(
		TEXT("/Game/Characters/MainCharc/FinalYab/Animation/MainCharcF_IK_Elec_Montage.MainCharcF_IK_Elec_Montage"));
	if (ElectricShockMontageFinder.Succeeded()) { ElectricShockMontage = ElectricShockMontageFinder.Object; }
	LibidoGaspingAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("LibidoGaspingAudio"));
	LibidoGaspingAudio->SetupAttachment(GetCapsuleComponent());
	LibidoGaspingAudio->bAutoActivate = false;
	LibidoGaspingAudio->bAllowSpatialization = false;
	static ConstructorHelpers::FObjectFinder<USoundBase> GaspingCue(
		TEXT("/Game/Sound/Other/Gasp_Cue.Gasp_Cue"));
	LibidoGaspingAudio->SetSound(GaspingCue.Object);
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);

	// The animation blueprint is owned by the blueprint asset (BP_PlayerCharc). Set
	// AnimBlueprintOverridePath in the class defaults only if it must be forced from code.
	AnimBlueprintOverridePath = FSoftClassPath();

	RestraintMontagePath = FSoftObjectPath(
		TEXT("/Game/Characters/Animation/Restraint/AM_Restraint_HandBack_F.AM_Restraint_HandBack_F"));
	IdleSequencePath = FSoftObjectPath(TEXT("/Game/Characters/Animation/Normal/Idle.Idle"));
	WalkSequencePath = FSoftObjectPath(TEXT("/Game/Characters/Animation/Normal/Walk.Walk"));
	RunSequencePath = FSoftObjectPath(TEXT("/Game/Characters/Animation/Normal/Run.Run"));

		
	// Don't rotate when the controller rotates. Let that just affect the camera.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// The follow camera must not collide with characters: only the world blocks it.
	// The spring arm probes on ECC_Camera, so characters ignore that channel.
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}
	if (USkeletalMeshComponent* MeshComponent = GetMesh())
	{
		MeshComponent->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f);

	// Note: For faster iteration times these variables, and many more, can be tweaked in the Character Blueprint
	// instead of recompiling to adjust them
	GetCharacterMovement()->JumpZVelocity = 500.f;
	GetCharacterMovement()->AirControl = 0.35f;

	// Walking is the default pace; holding Shift switches to running (see StartRunning).
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;

	// Jumping is not part of the design: no input is bound and JumpMaxCount stays 0.
	JumpMaxCount = 0;


	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;

	// Create a camera boom (pulls in towards the player if there is a collision)
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 400.0f;
	CameraBoom->bUsePawnControlRotation = true;

	// Create a follow camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	// Placeholder character name. The server will overwrite this once accounts and
	// character data exist; it is replicated so every client sees the same value.
	CharacterName = FText::FromString(TEXT("\u89D2\u8272\u540D"));
	// Note: The skeletal mesh and anim blueprint references on the Mesh component (inherited from Character) 
	// are set in the derived blueprint asset named ThirdPersonCharacter (to avoid direct content references in C++)
}

FVector AMyBondageLifeCharacter::GetNameplateLocation() const
{
	if (const USkeletalMeshComponent* MeshComponent = GetMesh())
	{
		if (MeshComponent->DoesSocketExist(NameplateAttachBone))
		{
			// Follow the actual head bone so the plate tracks animation.
			return MeshComponent->GetSocketLocation(NameplateAttachBone) + FVector(0.0f, 0.0f, NameplateHeadOffset * HeightScale);
		}
	}

	const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.0f;
	return GetActorLocation() + FVector(0.0f, 0.0f, CapsuleHalfHeight + NameplateHeadOffset * HeightScale);
}

FString AMyBondageLifeCharacter::GetNameplateText() const
{
	// Only the character's own name: the account id is no longer shown.
	return CharacterName.IsEmpty() ? FString(TEXT("\u89D2\u8272\u540D")) : CharacterName.ToString();
}
void AMyBondageLifeCharacter::SetCharacterName(const FText& InCharacterName)
{
	CharacterName = InCharacterName;
}

void AMyBondageLifeCharacter::SetCharacterIdentity(const FText& InCharacterName, int32 InCharacterClass, int64 InCreatedAtUnix, float InHeightScale, int32 InHairIndex)
{
	CharacterName = InCharacterName;
	CharacterClass = FMath::Clamp(InCharacterClass, 1, 4);
	CreatedAtUnix = InCreatedAtUnix;
	HeightScale = FMath::Clamp(InHeightScale, 0.5f, 2.0f);
	HairIndex = InHairIndex > 0 ? InHairIndex : 1;
	if (MakeupIndex <= 0) { MakeupIndex = 1; }

	ApplyHeightScale();
	ApplyHairStyle();
}

void AMyBondageLifeCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AMyBondageLifeCharacter, CharacterName);
	DOREPLIFETIME(AMyBondageLifeCharacter, CharacterClass);
	DOREPLIFETIME(AMyBondageLifeCharacter, CreatedAtUnix);
	DOREPLIFETIME(AMyBondageLifeCharacter, HeightScale);
	DOREPLIFETIME(AMyBondageLifeCharacter, ReplicatedMeshRelativeLocation);
	DOREPLIFETIME(AMyBondageLifeCharacter, ReplicatedMeshScale);
	DOREPLIFETIME(AMyBondageLifeCharacter, HairIndex);
	DOREPLIFETIME(AMyBondageLifeCharacter, bRestraintPoseActive);
	DOREPLIFETIME(AMyBondageLifeCharacter, bRunning);
	DOREPLIFETIME(AMyBondageLifeCharacter, RestraintSlots);
	DOREPLIFETIME(AMyBondageLifeCharacter, RestraintItemIds);
	DOREPLIFETIME(AMyBondageLifeCharacter, RestraintGears);
	DOREPLIFETIME(AMyBondageLifeCharacter, RestraintOnStates);
	DOREPLIFETIME(AMyBondageLifeCharacter, bRestraintArm);
	DOREPLIFETIME(AMyBondageLifeCharacter, bRestraintInGag);
	DOREPLIFETIME(AMyBondageLifeCharacter, bRestraintBlind);
	DOREPLIFETIME(AMyBondageLifeCharacter, BondageBinderDisplayName);
	DOREPLIFETIME(AMyBondageLifeCharacter, BondageTargetDisplayName);
	DOREPLIFETIME(AMyBondageLifeCharacter, RestraintBlindLevel);
	DOREPLIFETIME(AMyBondageLifeCharacter, OutfitSlots);
	DOREPLIFETIME(AMyBondageLifeCharacter, OutfitItemIds);
	DOREPLIFETIME(AMyBondageLifeCharacter, OutfitColorHex);
	DOREPLIFETIME(AMyBondageLifeCharacter, HandItemId);
	DOREPLIFETIME(AMyBondageLifeCharacter, MakeupIndex);
	DOREPLIFETIME(AMyBondageLifeCharacter, EyeIndex);
	DOREPLIFETIME(AMyBondageLifeCharacter, BreastIndex);
	DOREPLIFETIME(AMyBondageLifeCharacter, WaistIndex);
	DOREPLIFETIME(AMyBondageLifeCharacter, ThighIndex);
	DOREPLIFETIME(AMyBondageLifeCharacter, ShoulderIndex);
	DOREPLIFETIME(AMyBondageLifeCharacter, ButtIndex);
	DOREPLIFETIME(AMyBondageLifeCharacter, IdlePoseType);
	DOREPLIFETIME(AMyBondageLifeCharacter, WalkPoseType);
	DOREPLIFETIME(AMyBondageLifeCharacter, bEmoteIgnoreHeel);
	DOREPLIFETIME(AMyBondageLifeCharacter, RoomActionAnimationFlags);
	DOREPLIFETIME(AMyBondageLifeCharacter, bFurnitureIgnoreHeel);
	DOREPLIFETIME_CONDITION(AMyBondageLifeCharacter, PlacementSnapshotLocation, COND_SimulatedOnly);
	DOREPLIFETIME_CONDITION(AMyBondageLifeCharacter, PlacementSnapshotSerial, COND_SimulatedOnly);
	DOREPLIFETIME_CONDITION(AMyBondageLifeCharacter, PlacementSnapshotMode, COND_SimulatedOnly);
	DOREPLIFETIME(AMyBondageLifeCharacter, ReplicatedTractionLeaderAccount);
	DOREPLIFETIME(AMyBondageLifeCharacter, SkinColorIndex);
	DOREPLIFETIME(AMyBondageLifeCharacter, LegBoundType);
	DOREPLIFETIME(AMyBondageLifeCharacter, IgnoredRestraintSlots);
	DOREPLIFETIME(AMyBondageLifeCharacter, AccountName);
	DOREPLIFETIME(AMyBondageLifeCharacter, SkinId);
	DOREPLIFETIME(AMyBondageLifeCharacter, bSitting);
	DOREPLIFETIME(AMyBondageLifeCharacter, SittingLocation);
	DOREPLIFETIME(AMyBondageLifeCharacter, SittingRotation);
	DOREPLIFETIME(AMyBondageLifeCharacter, SittingOffset);
	DOREPLIFETIME(AMyBondageLifeCharacter, OccupiedSeat);
	DOREPLIFETIME(AMyBondageLifeCharacter, OccupiedSeatPoint);
	DOREPLIFETIME(AMyBondageLifeCharacter, HangingCableFurnitureKey);
	DOREPLIFETIME(AMyBondageLifeCharacter, RestraintColorArray);
	DOREPLIFETIME(AMyBondageLifeCharacter, bRestraintLeg);
	DOREPLIFETIME(AMyBondageLifeCharacter, bCantMove);
	DOREPLIFETIME(AMyBondageLifeCharacter, bElectricStunned);
	DOREPLIFETIME(AMyBondageLifeCharacter, bInPetMode);
}
void AMyBondageLifeCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{

	// Mouse wheel zoom goes through the plain input component: the wheel is not
	// mapped as an action in the default mapping context.
	if (PlayerInputComponent)
	{
		PlayerInputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AMyBondageLifeCharacter::ZoomIn);
		PlayerInputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AMyBondageLifeCharacter::ZoomOut);
	}
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent)) {
		
		// Jumping is intentionally not bound: the character cannot jump.

		// Sprint: Shift is not part of the mapping context, so bind the key directly.
		PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Pressed, this, &AMyBondageLifeCharacter::StartRunning);
		PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Released, this, &AMyBondageLifeCharacter::StopRunning);
		PlayerInputComponent->BindKey(EKeys::RightShift, IE_Pressed, this, &AMyBondageLifeCharacter::StartRunning);
		PlayerInputComponent->BindKey(EKeys::RightShift, IE_Released, this, &AMyBondageLifeCharacter::StopRunning);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AMyBondageLifeCharacter::Move);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &AMyBondageLifeCharacter::Look);

		// Looking
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AMyBondageLifeCharacter::Look);
	}
	else
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("'%s' Failed to find an Enhanced Input component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}

void AMyBondageLifeCharacter::Move(const FInputActionValue& Value)
{
	// input is a Vector2D
	const FVector2D MovementVector = Value.Get<FVector2D>();

	if (bBlockMoveInput)
	{
		// 家具交互期间：WASD 用来小范围平移固定摄像机。
		if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetController()))
		{
			if (PC->IsInFurnitureInteraction())
			{
				PC->ApplyFurnitureCameraPan(MovementVector);
			}
		}
		return;
	}

	// route the input
	DoMove(MovementVector.X, MovementVector.Y);
}

void AMyBondageLifeCharacter::Look(const FInputActionValue& Value)
{
	// input is a Vector2D
	const FVector2D LookAxisVector = Value.Get<FVector2D>();

	if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetController()))
	{
		if (PC->IsInFurnitureInteraction())
		{
			// 家具交互期间：鼠标只旋转固定摄像机（±30°），不转角色。
			PC->ApplyFurnitureCameraLook(LookAxisVector);
			return;
		}
	}

	// route the input
	DoLook(LookAxisVector.X, LookAxisVector.Y);
}

void AMyBondageLifeCharacter::DoMove(float Right, float Forward)
{
	if (GetController() != nullptr)
	{
		// find out which way is forward
		const FRotator Rotation = GetController()->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		// get forward vector
		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);

		// get right vector 
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		// add movement 
		AddMovementInput(ForwardDirection, Forward);
		AddMovementInput(RightDirection, Right);
	}
}

void AMyBondageLifeCharacter::DoLook(float Yaw, float Pitch)
{
	if (GetController() != nullptr)
	{
		// add yaw and pitch input to controller
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void AMyBondageLifeCharacter::DoJumpStart()
{
	// signal the character to jump
	Jump();
}

void AMyBondageLifeCharacter::DoJumpEnd()
{
	// signal the character to stop jumping
	StopJumping();
}

void AMyBondageLifeCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Reference values must be taken before anything is scaled.
	CaptureBasePose();

	ApplyHeightScale();
	ApplyHairStyle();

	// Use the copied AnimBP from now on, then restore the replicated pose state.
	ApplyAnimBlueprintOverride();
	OnRep_RoomActionAnimation();
	if (bSitting)
	{
		ApplySitting();
	}
	ApplySkin();
	RestraintMontagePath.TryLoad();   // warm the asset so the first toggle does not hitch
	RefreshRestraintPose();
	ApplyRestraintMovementLimits();
	ApplyHandItem();
	SetInGagAnimFlag(bRestraintInGag);

	// Remember the designed camera distance: the wheel zoom keeps the range at
	// 0.5x - 1.5x of it.
	if (const USpringArmComponent* Boom = GetCameraBoom())
	{
		DefaultArmLength = Boom->TargetArmLength;
		TargetArmLength = DefaultArmLength;
	}
}

void AMyBondageLifeCharacter::ZoomIn()
{
	if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetController()))
	{
		if (PC->IsInFurnitureInteraction())
		{
			PC->ApplyFurnitureCameraZoom(-5.0f);
			return;
		}
	}
	if (DefaultArmLength <= 0.0f || !GetCameraBoom())
	{
		return;
	}

	// Closest allowed distance is half of the default.
	TargetArmLength = FMath::Max(TargetArmLength - ZoomStep, DefaultArmLength * 0.5f);
}

void AMyBondageLifeCharacter::ZoomOut()
{
	if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetController()))
	{
		if (PC->IsInFurnitureInteraction())
		{
			PC->ApplyFurnitureCameraZoom(5.0f);
			return;
		}
	}
	if (DefaultArmLength <= 0.0f || !GetCameraBoom())
	{
		return;
	}

	// Farthest allowed distance is 1.5x of the default.
	TargetArmLength = FMath::Min(TargetArmLength + ZoomStep, DefaultArmLength * 1.5f);
}

void AMyBondageLifeCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	KeepSeatFacing();

	USpringArmComponent* Boom = GetCameraBoom();
	if (Boom && TargetArmLength > 0.0f)
	{
		// Smooth so a single notch does not snap the camera.
		Boom->TargetArmLength = FMath::FInterpTo(Boom->TargetArmLength, TargetArmLength, DeltaSeconds, 8.0f);
	}

	// The AnimBP owns locomotion; only the restraint montage state is tracked here.
	if (bRestraintPoseActive)
	{
		RefreshRestraintPose();
	}

	ReleaseUnsupportedIdleLedge(DeltaSeconds);
	if (HasAuthority())
	{
		PublishPlacementSnapshot(DeltaSeconds);
		UpdateRestraintSoundTimers(DeltaSeconds);
	}
	UpdateRemoteBreastSprings();
	if (HandItemInteractionType != 0 && !bHandItemInteractionApplied)
	{
		ApplyHandItemInteractionType(HandItemInteractionType);
	}
	if (HandItemHoldMontage && !CurrentEmote)
	{
		if (UAnimInstance* BodyAnim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
		{
			if (!BodyAnim->Montage_IsPlaying(HandItemHoldMontage))
			{
				RefreshHandItemHoldAnimation();
			}
		}
	}

	// 移动时停止表情动作。
	if (CurrentEmote)
	{
		if (CurrentEmote != RoomActionMontage
			&& (GetVelocity().SizeSquared2D() > 100.0f || GetPendingMovementInputVector().SizeSquared() > 0.01f))
		{
			StopEmote();
		}
	
		if (UAnimInstance* EmoteAnim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
		{
			if (EmoteAnim->Montage_IsPlaying(CurrentEmote) == false)
			{
				StopEmote();
			}
		}
	}

	UpdateEmojiFaceAnimation(DeltaSeconds);

	// 坐着时按移动键（WASD）立即起身。
	if (bSitting && GetWorld())
	{
		const APlayerController* OwningPC = Cast<APlayerController>(GetController());
		const bool bMoveKeyDown = OwningPC && (
			OwningPC->IsInputKeyDown(EKeys::W) || OwningPC->IsInputKeyDown(EKeys::A)
			|| OwningPC->IsInputKeyDown(EKeys::S) || OwningPC->IsInputKeyDown(EKeys::D));

		if (bMoveKeyDown)
		{
			ServerStandUp();
		}
	}

	// 隐藏材质兜底重申（每 3 秒）
	if (RestraintHiddenParts.Num() + OutfitHiddenParts.Num() > 0)
	{
		HideReassertAccumulator += DeltaSeconds;
		if (HideReassertAccumulator >= 3.0f)
		{
			HideReassertAccumulator = 0.0f;
			ApplyBodyPartHiding();
		}
	}
	ApplyBlindEffect(DeltaSeconds);

	// 高潮期间锁定镜头距离，避免被其它逻辑（坐姿/滚轮）改回去。
	if (bClimaxActive && ClimaxLockedArmLength > 0.0f)
	{
		if (USpringArmComponent* LockedBoom = GetCameraBoom())
		{
			LockedBoom->TargetArmLength = ClimaxLockedArmLength;
		}
	}

	if (bCantMove)
	{
		if (UCharacterMovementComponent* Movement = GetCharacterMovement())
		{
			Movement->StopMovementImmediately();
			Movement->MaxWalkSpeed = 0.0f;
		}
	}
}

void AMyBondageLifeCharacter::OnRep_HeightScale()
{
	ApplyHeightScale();
}

void AMyBondageLifeCharacter::ApplyHeightScale()
{
	// Actor-scale approach: scale the whole pawn uniformly. The capsule, the mesh and
	// every attached restraint scale together, so the feet stay on the capsule bottom
	// by construction and the value replicates with the actor transform (no custom
	// replication, no offset maths).
	// Always on: a blueprint may still carry the old disabled default.
	const float Scale = FMath::Clamp(HeightScale, 0.5f, 2.0f);

	UE_LOG(LogMyBondageLife, Log, TEXT("[Height] apply requested=%.2f current=%.2f"), Scale, GetActorScale3D().Z);

	if (!FMath::IsNearlyEqual(GetActorScale3D().Z, Scale, 0.001f))
	{
		SetActorScale3D(FVector(Scale));
	}

	ConfigureLedgeSupport();

	if (AMyBondageLifeFurnitureBase* Furniture = HangingCableFurniture.Get(); Furniture && Furniture->ScaleAdapt)
	{
		Furniture->AdaptToOccupant(this);
		const FVector Anchor = Furniture->GetInteractionLocation()
			+ FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		SetActorLocation(Anchor, false, nullptr, ETeleportType::TeleportPhysics);
	}

	// 坐着时改身高：重新按新缩放贴合坐点，否则坐姿会错位。
	if (bSitting)
	{
		ApplySitting();
	}
	else
	{
		RefreshMeshPlacement();
	}
}

void AMyBondageLifeCharacter::OnRep_HairIndex()
{
	ApplyHairStyle();
}

void AMyBondageLifeCharacter::ApplyHairStyle()
{
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh)
	{
		return;
	}

	USkeletalMesh* HairMesh = FMyBondageLifeHairCatalog::LoadMesh(HairIndex);
	const auto HasPostProcessAnim = [](const USkeletalMesh* Candidate)
	{
		return Candidate && Candidate->GetPostProcessAnimBlueprint() != nullptr;
	};
	const bool bPostProcessHair = HasPostProcessAnim(HairMesh);
	// Leaving a post-process hair: restore the regular hair component setup.
	if (!bPostProcessHair && HairComponent && HasPostProcessAnim(HairComponent->GetSkeletalMeshAsset()))
	{
		HairComponent->RemoveTickPrerequisiteComponent(BodyMesh);
		HairComponent->SetCollisionProfileName(TEXT("CharacterMesh"));
	}
	if (!HairMesh)
	{
		if (HairComponent)
		{
			HairComponent->SetSkeletalMeshAsset(nullptr);
			HairComponent->SetVisibility(false);
		}
		return;
	}

	// Created on demand: only characters that actually wear hair pay for it.
	if (!HairComponent)
	{
		HairComponent = NewObject<USkeletalMeshComponent>(this, TEXT("HairComponent"));
		if (!HairComponent)
		{
			return;
		}

		HairComponent->SetupAttachment(BodyMesh);
		HairComponent->RegisterComponent();
		// 布料模拟依赖组件的碰撞：NoCollision 时头发不会与身体发生碰撞。
		HairComponent->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		HairComponent->SetCollisionProfileName(TEXT("CharacterMesh"));
		HairComponent->SetGenerateOverlapEvents(false);
		HairComponent->SetCastShadow(true);
	}

	// Post-process hair (for example physics hair with its own skeleton) copies
	// the body pose from its attached parent. Keep its component space aligned with
	// the body mesh: a leader pose would skip the post-process graph, and a head
	// socket would apply the head transform twice.
	if (bPostProcessHair)
	{
		HairComponent->SetLeaderPoseComponent(nullptr);
		HairComponent->AttachToComponent(BodyMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		HairComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	HairComponent->SetSkeletalMeshAsset(HairMesh);

	// Non-post-process hair that shares the body skeleton follows the animation
	// through master pose; anything else is parented to the head socket instead.
	const USkeletalMesh* HairAsset = HairComponent->GetSkeletalMeshAsset();
	const bool bSameSkeleton = HairAsset && BodyMesh->GetSkeletalMeshAsset()
		&& HairAsset->GetSkeleton() == BodyMesh->GetSkeletalMeshAsset()->GetSkeleton();

	if (bPostProcessHair)
	{
		HairComponent->AddTickPrerequisiteComponent(BodyMesh);
	}
	else if (bSameSkeleton)
	{
		HairComponent->SetMasterPoseComponent(BodyMesh);
		HairComponent->AttachToComponent(BodyMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}
	else
	{
		HairComponent->SetMasterPoseComponent(nullptr);
		HairComponent->AttachToComponent(
			BodyMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("head"));
	}

	HairComponent->SetVisibility(!bHairHiddenByOutfit, true);
	HairComponent->SetHiddenInGame(bHairHiddenByOutfit, true);

	UE_LOG(LogMyBondageLife, Log,
		TEXT("Hair: style %d -> %s (sameSkeleton=%d, headSocket=%d, postProcess=%d, extent=%s)"),
		HairIndex, *GetNameSafe(HairAsset), bSameSkeleton ? 1 : 0,
		BodyMesh->DoesSocketExist(TEXT("head")) ? 1 : 0,
		bPostProcessHair ? 1 : 0,
		*HairAsset->GetBounds().BoxExtent.ToString());
}

void AMyBondageLifeCharacter::SetRestraintPose(bool bActive)
{
	if (bRestraintPoseActive == bActive)
	{
		return;
	}

	bRestraintPoseActive = bActive;
	RefreshRestraintPose();
	ApplyRestraintMovementLimits();
}

void AMyBondageLifeCharacter::OnRep_RestraintPose()
{
	RefreshRestraintPose();
	ApplyRestraintMovementLimits();
}

void AMyBondageLifeCharacter::ApplyAnimBlueprintOverride()
{
	USkeletalMeshComponent* MeshComponent = GetMesh();
	if (!MeshComponent)
	{
		return;
	}

	// No override configured: keep whatever Anim Class the blueprint set on the mesh.
	if (AnimBlueprintOverridePath.IsNull())
	{
		return;
	}

	UClass* AnimClass = AnimBlueprintOverridePath.TryLoadClass<UAnimInstance>();
	if (!AnimClass)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Animation: '%s' not found."),
			*AnimBlueprintOverridePath.ToString());
		return;
	}

	MeshComponent->SetAnimationMode(EAnimationMode::AnimationBlueprint);

	MeshComponent->SetAnimInstanceClass(AnimClass);
	UE_LOG(LogMyBondageLife, Log, TEXT("Animation: using %s."), *AnimClass->GetName());
}

void AMyBondageLifeCharacter::UpdateLocomotionAnimation()
{
	USkeletalMeshComponent* MeshComponent = GetMesh();
	if (!MeshComponent)
	{
		return;
	}

	// The restraint pose owns the mesh while it is active.
	if (bRestraintPoseActive)
	{
		return;
	}

	const float Speed2D = GetVelocity().Size2D();
	const FSoftObjectPath* ChosenPath = &IdleSequencePath;

	if (Speed2D >= 10.0f)
	{
		const float WalkLimit = (WalkSpeed + RunSpeed) * 0.5f;
		ChosenPath = Speed2D < WalkLimit ? &WalkSequencePath : &RunSequencePath;
	}

	UAnimSequence* Sequence = Cast<UAnimSequence>(ChosenPath->TryLoad());
	if (!Sequence || Sequence == CurrentLocomotionSequence)
	{
		return;
	}

	CurrentLocomotionSequence = Sequence;
	MeshComponent->PlayAnimation(Sequence, true);

	UE_LOG(LogMyBondageLife, Verbose, TEXT("Animation: locomotion -> %s (speed %.1f)."),
		*Sequence->GetName(), Speed2D);
}

void AMyBondageLifeCharacter::RefreshRestraintPose()
{
	USkeletalMeshComponent* MeshComponent = GetMesh();
	if (!MeshComponent)
	{
		return;
	}

	UAnimInstance* AnimInstance = MeshComponent->GetAnimInstance();
	if (!AnimInstance)
	{
		return;
	}

	// The equipped items decide the pose; the debug path is only a fallback.
	// The pose is derived from the replicated item list, never from a stale flag:
	// a desynced bool used to leave remote clients stuck in the old montage.
	if (!ActiveUpAnmi)
	{
		// Stop only the montage we started: the gag slot may be playing on top.
		if (PlayingPoseAnmi && AnimInstance->Montage_IsPlaying(PlayingPoseAnmi))
		{
			AnimInstance->Montage_Stop(0.2f, PlayingPoseAnmi);
		}
		PlayingPoseAnmi = nullptr;
		UE_LOG(LogMyBondageLife, Log, TEXT("Animation: restraint pose off."));
		return;
	}

	UAnimMontage* Montage = ActiveUpAnmi.Get();
	if (!Montage)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Animation: montage not found."));
		return;
	}

	// 换装时同一槽位会替换蒙太奇：先把旧姿势停掉，否则新旧两段会叠加混合。
	if (PlayingPoseAnmi && PlayingPoseAnmi != Montage)
	{
		AnimInstance->Montage_Stop(0.12f, PlayingPoseAnmi);
		PlayingPoseAnmi = nullptr;
	}

	if (!AnimInstance->Montage_IsPlaying(Montage))
	{
		// Played through the AnimBP slot, so locomotion keeps running underneath;
		// bStopAllMontages = false keeps the gag slot playing on top.
		AnimInstance->Montage_Play(Montage, 1.0f, EMontagePlayReturnType::MontageLength, 0.0f, false);
		PlayingPoseAnmi = Montage;
		UE_LOG(LogMyBondageLife, Log, TEXT("Animation: restraint pose on."));
	}
}
void AMyBondageLifeCharacter::StartRunning()
{
	SetRunning(true);
}

void AMyBondageLifeCharacter::StopRunning()
{
	SetRunning(false);
}

void AMyBondageLifeCharacter::SetRunning(bool bNewRunning)
{
	if (bRunning == bNewRunning)
	{
		return;
	}

	bRunning = bNewRunning;
	ApplyMoveSpeed();

	if (!HasAuthority())
	{
		ServerSetRunning(bNewRunning);
	}
}

void AMyBondageLifeCharacter::ServerSetRunning_Implementation(bool bNewRunning)
{
	SetRunning(bNewRunning);
}

void AMyBondageLifeCharacter::OnRep_Running()
{
	ApplyMoveSpeed();
}

void AMyBondageLifeCharacter::ApplyMoveSpeed()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement)
	{
		return;
	}

	// Leg restraints make running impossible; CantMove stops the pawn entirely.
	if (bCantMove || bElectricStunned)
	{
		Movement->MaxWalkSpeed = 0.0f;
		if (bCantMove)
		{
			SetRunning(false);
		}
		return;
	}

	if (bRestraintLeg)
	{
		SetRunning(false);
	}

	float Speed = bRunning ? RunSpeed : WalkSpeed;
	if (bRestraintLeg && (LegBoundType == 0 || LegBoundType == 1))
	{
		// 缓行：仅 Leg_Free / Leg_Together 的腿部拘束，行走速度为正常步行的 50%。
		Speed *= 0.5f;
	}
	if (bInPetMode)
	{
		Speed *= 0.4f;
	}
	Movement->MaxWalkSpeed = Speed;
}

// ---------------------------------------------------------------------------
// Restraints
// ---------------------------------------------------------------------------

void AMyBondageLifeCharacter::SetRestraints(const TArray<int32>& InSlots, const TArray<FName>& InItems)
{
	if (RestraintSlots == InSlots && RestraintItemIds == InItems)
	{
		return;
	}

	RestraintSlots = InSlots;
	RestraintItemIds = InItems;

	ApplyRestraints();
}

void AMyBondageLifeCharacter::SetRestraintGears(const TArray<int32>& InGears)
{
	if (RestraintGears == InGears)
	{
		return;
	}

	RestraintGears = InGears;
	ApplyRestraints();
}

void AMyBondageLifeCharacter::SetRestraintOnStates(const TArray<uint8>& InStates)
{
	if (RestraintOnStates == InStates)
	{
		return;
	}

	RestraintOnStates = InStates;
	ApplyRestraints();
}

void AMyBondageLifeCharacter::OnRep_Restraints()
{
	ApplyRestraints();
}

void AMyBondageLifeCharacter::ApplyRestraints()
{
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh)
	{
		return;
	}

	OnVisualRefreshStarted.Broadcast();

	// Rebuild from scratch: the list is small and this keeps the state consistent.
	for (USkeletalMeshComponent* Component : RestraintComponents)
	{
		if (Component)
		{
			Component->DestroyComponent();
		}
	}
	RestraintComponents.Reset();
	RestraintComponentsBySlot.Reset();
	RestraintSoundTimers.Reset();

	bRestraintArm = false;
	bRestraintInGag = false;
	bRestraintBlind = false;
	bRestraintEarOccluded = false;
	RestraintBlindLevel = 0;
	bRestraintLeg = false;
	bCantMove = false;
	RestraintElecTotal = 0.0f;
	const bool bWasInPetMode = bInPetMode;
	bool bDerivedPetMode = false;
	ActiveUpAnmi = nullptr;
	ActiveGagAnmi = nullptr;

	int32 BestSlot = MAX_int32;
	int32 BestGagSlot = MAX_int32;

	TSet<FName> HiddenParts;
	uint8 NewLegBoundType = 0;

	for (int32 Index = 0; Index < RestraintItemIds.Num(); ++Index)
	{
		const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(RestraintItemIds[Index]);
		if (!Item)
		{
			continue;
		}

		// The derived states are a logical OR across every worn item.
		const int32 Slot = RestraintSlots.IsValidIndex(Index) ? RestraintSlots[Index] : Item->Slot;
		if (IsRestraintSlotIgnored(Slot))
		{
			continue;
		}
		const int32 CurrentGear = FMath::Clamp(
			RestraintGears.IsValidIndex(Index) ? RestraintGears[Index] : 1,
			1, Item->GetEffectiveMaxGear());
		const bool bIsOn = !RestraintOnStates.IsValidIndex(Index) || RestraintOnStates[Index] != 0;

		bRestraintArm |= Item->bRestraintArm;
		bRestraintInGag |= Item->bInGag;
		bRestraintEarOccluded |= Item->bInPlug;
		for (const FString& PartName : Item->HideBodyParts)
		{
			HiddenParts.Add(FName(*PartName));
		}

		if (Item->bIsBlind)
		{
			bRestraintBlind = true;
			RestraintBlindLevel = FMath::Max(RestraintBlindLevel, FMath::Clamp(Item->BlindLevel, 1, 3));
		}
		bRestraintLeg |= Item->bRestraintLeg;
		if (Item->bRestraintLeg && Item->LegBoundType > 0)
		{
			NewLegBoundType = static_cast<uint8>(FMath::Max<int32>(NewLegBoundType, Item->LegBoundType));
		}
		bCantMove |= Item->bCantMove;
		if (bIsOn)
		{
			RestraintElecTotal += FMath::Max(0.0f, Item->GetElecForGear(CurrentGear));
		}
		bDerivedPetMode |= Item->bInPetMode;

		if (bIsOn && HasAuthority() && Item->SoundPlayCd > 0.0f && !Item->Sound.IsNull())
		{
			FMyBondageLifeRestraintSoundTimer Timer;
			Timer.SoundPath = Item->Sound.ToSoftObjectPath().ToString();
			Timer.Interval = Item->SoundPlayCd;
			Timer.Remaining = Timer.Interval;
			RestraintSoundTimers.Add(MoveTemp(Timer));
		}


		// Several items may bring a pose: the lowest slot wins (configuration error).
		if (UAnimMontage* Montage = Item->UpAnmi.LoadSynchronous())
		{
			if (Slot < BestSlot)
			{
				ActiveUpAnmi = Montage;
				BestSlot = Slot;
			}
		}

		// Head only montage: independent of UpAnmi, lowest slot wins as well.
		if (UAnimMontage* GagMontage = Item->GagAnmi.LoadSynchronous())
		{
			if (Slot < BestGagSlot)
			{
				ActiveGagAnmi = GagMontage;
				BestGagSlot = Slot;
			}
		}

		if (USkeletalMesh* WornMesh = Item->Mesh.LoadSynchronous())
		{
			USkeletalMeshComponent* Component = NewObject<USkeletalMeshComponent>(this);
			if (!Component)
			{
				continue;
			}

			Component->SetupAttachment(BodyMesh);
			Component->RegisterComponent();
			Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Component->SetCollisionProfileName(TEXT("CharacterMesh"));

			Component->SetGenerateOverlapEvents(false);
			Component->SetSkeletalMeshAsset(WornMesh);

			const bool bSameSkeleton = BodyMesh->GetSkeletalMeshAsset()
				&& WornMesh->GetSkeleton() == BodyMesh->GetSkeletalMeshAsset()->GetSkeleton();

			if (bSameSkeleton)
			{
				Component->SetMasterPoseComponent(BodyMesh);
				Component->AttachToComponent(BodyMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			}
			else
			{
				Component->AttachToComponent(BodyMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("spine_03"));
			}

			RestraintComponents.Add(Component);
			RestraintComponentsBySlot.Add(Slot, Component);
		}
	}

	// Drive the pose from the equipped items: any item with UpAnmi wins, the lowest
	// slot plays first; none means back to the normal pose.
	SetRestraintPose(ActiveUpAnmi != nullptr);
	ApplyRestraintGearMorphs();

	// The owning client must apply it immediately as well (replication may be a tick late).
	RefreshRestraintPose();
	LegBoundType = NewLegBoundType;
	ApplyRestraintMovementLimits();
	RefreshElectricShockTimer();
	SetInGagAnimFlag(bRestraintInGag);
	RefreshGagPose();

	// 客户端不要把复制来的 bInPetMode 覆盖掉：客户端只负责显示，服务器才是权威。
	if (HasAuthority())
	{
		bInPetMode = bDerivedPetMode;
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: %d item(s) applied (arm=%d leg=%d cantmove=%d pet=%d)."),
		RestraintItemIds.Num(), bRestraintArm ? 1 : 0, bRestraintLeg ? 1 : 0, bCantMove ? 1 : 0, bDerivedPetMode ? 1 : 0);

	if (bWasInPetMode != bInPetMode)
	{
		RefreshMeshPlacement();
		ApplyPetCameraOffset();
		ApplyMoveSpeed();
		OnPetModeChanged(bInPetMode);
	}

	RestraintHiddenParts = HiddenParts;
	ApplySkin();
	ApplyRestraintColors();
	ApplyBodyPartHiding();
	ApplyLegBoundType();
	OnVisualRefreshFinished.Broadcast();
}

FName AMyBondageLifeCharacter::GetGagProfileId() const
{
	// 找第一件"算作堵嘴"的已穿戴道具，用它的 Enum_GagType 决定用哪个混淆档位。
	TSet<FName> HiddenParts;
	uint8 NewLegBoundType = 0;

	for (int32 Index = 0; Index < RestraintItemIds.Num(); ++Index)
	{
		const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(RestraintItemIds[Index]);
		if (!Item || !Item->bInGag)
		{
			continue;
		}

		if (Item->bHasGagType)
		{
			const FName Profile = FMyBondageLifeGagTypeMap::ToProfileId(Item->GagType);
			if (!Profile.IsNone())
			{
				return Profile;
			}
		}

		// 旧数据没配 GagType：退回默认口球档位，避免"戴着却还能正常说话"。
		return FMyBondageLifeGagTypeMap::GetDefaultProfileId();
	}

	return NAME_None;
}

FName AMyBondageLifeCharacter::GetHearingGagProfileId() const
{
	// 需求优先级（高 → 低）：密封头套XL > 密封头套 > 布条封口XL > 布条封口 > 填塞XL > 填塞
	// > 面板口枷XL > 面板口枷 > 口球XL > 口球 > 开口环XL > 开口环
	static const TCHAR* PriorityNames[] = {
		TEXT("密封头套XL"), TEXT("密封头套"),
		TEXT("布条封口XL"), TEXT("布条封口"),
		TEXT("填塞XL"), TEXT("填塞"),
		TEXT("面板口枷XL"), TEXT("面板口枷"),
		TEXT("口球XL"), TEXT("口球"),
		TEXT("开口环XL"), TEXT("开口环")
	};

	TSet<FName> WornProfiles;
	for (const FName& ItemId : RestraintItemIds)
	{
		const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(ItemId);
		if (!Item || !Item->bInPlug || !Item->bHasGagType)
		{
			continue;
		}
		const FName Profile = FMyBondageLifeGagTypeMap::ToProfileId(Item->GagType);
		if (!Profile.IsNone())
		{
			WornProfiles.Add(Profile);
		}
	}

	for (const TCHAR* Name : PriorityNames)
	{
		const FName Profile = FMyBondageLifeGarbler::ResolveProfileId(Name);
		if (!Profile.IsNone() && WornProfiles.Contains(Profile))
		{
			return Profile;
		}
	}

	return NAME_None;
}

void AMyBondageLifeCharacter::RefreshGagPose()
{
	USkeletalMeshComponent* MeshComponent = GetMesh();
	UAnimInstance* AnimInstance = MeshComponent ? MeshComponent->GetAnimInstance() : nullptr;
	if (!AnimInstance)
	{
		return;
	}

	if (!ActiveGagAnmi)
	{
		if (PlayingGagAnmi && AnimInstance->Montage_IsPlaying(PlayingGagAnmi))
		{
			AnimInstance->Montage_Stop(0.2f, PlayingGagAnmi);
		}
		PlayingGagAnmi = nullptr;
		return;
	}

	if (PlayingGagAnmi == ActiveGagAnmi && AnimInstance->Montage_IsPlaying(ActiveGagAnmi))
	{
		return;
	}

	if (PlayingGagAnmi && AnimInstance->Montage_IsPlaying(PlayingGagAnmi))
	{
		AnimInstance->Montage_Stop(0.15f, PlayingGagAnmi);
	}

	// The montage carries its own slot (GagSlot), so it layers on top of locomotion
	// and of the UpAnmi pose.
	// bStopAllMontages = false: the body pose may be playing on top of this one.
	AnimInstance->Montage_Play(ActiveGagAnmi, 1.0f, EMontagePlayReturnType::MontageLength, 0.0f, false);
	PlayingGagAnmi = ActiveGagAnmi;

	// Hold the pose by looping its first section.
	if (ActiveGagAnmi->CompositeSections.Num() > 0)
	{
		const FName SectionName = ActiveGagAnmi->CompositeSections[0].SectionName;
		AnimInstance->Montage_SetNextSection(SectionName, SectionName, ActiveGagAnmi);
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Animation: gag pose on (%s)."), *ActiveGagAnmi->GetName());
}

void AMyBondageLifeCharacter::SetInGagAnimFlag(bool bActive)
{
	bInGagAnimFlag = bActive;
	InGagAnimFlagRetries = 0;
	ApplyInGagAnimFlag();
}

void AMyBondageLifeCharacter::ApplyInGagAnimFlag()
{
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Anim)
	{
		if (FBoolProperty* FlagProperty = FindFProperty<FBoolProperty>(
			Anim->GetClass(), TEXT("InGag")))
		{
			FlagProperty->SetPropertyValue_InContainer(Anim, bInGagAnimFlag);
			return;
		}
	}

	// AnimBP / 变量可能晚一点才就绪，短时间重试几次。
	if (InGagAnimFlagRetries < 20 && GetWorld())
	{
		++InGagAnimFlagRetries;
		FTimerHandle RetryHandle;
		GetWorld()->GetTimerManager().SetTimer(RetryHandle,
			FTimerDelegate::CreateWeakLambda(this, [this]() { ApplyInGagAnimFlag(); }), 0.1f, false);
	}
}

void AMyBondageLifeCharacter::OnRep_MeshPlacement()
{
	// Applying the replica before the reference exists would poison the base capture.
	if (!bBasePoseCaptured)
	{
		return;
	}

	USkeletalMeshComponent* MeshComponent = GetMesh();
	if (!MeshComponent || ReplicatedMeshRelativeLocation.IsZero())
	{
		return;
	}

	MeshComponent->SetRelativeScale3D(ReplicatedMeshScale);
	RefreshMeshPlacement();
}
void AMyBondageLifeCharacter::CaptureBasePose()
{
	if (bBasePoseCaptured)
	{
		return;
	}

	USkeletalMeshComponent* RefMesh = GetMesh();
	UCapsuleComponent* RefCapsule = GetCapsuleComponent();
	if (!RefMesh || !RefCapsule)
	{
		return;
	}

	BaseCapsuleHalfHeight = RefCapsule->GetUnscaledCapsuleHalfHeight();
	BaseCapsuleRadius = RefCapsule->GetUnscaledCapsuleRadius();
	BaseMeshRelativeLocation = RefMesh->GetRelativeLocation();
	BaseMeshScale = RefMesh->GetRelativeScale3D();
	bBasePoseCaptured = true;
}
void AMyBondageLifeCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// Runs after the blueprint's component values are applied but before any scaling,
	// so this is the only place where the reference is guaranteed to be correct.
	CaptureBasePose();
	ConfigureLedgeSupport();
}

void AMyBondageLifeCharacter::ConfigureLedgeSupport()
{
	if (const UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		UCharacterMovementComponent* Movement = GetCharacterMovement();
		// A shallow contact with the outside of the capsule should not support it.
		Movement->PerchRadiusThreshold = Capsule->GetScaledCapsuleRadius() * 0.75f;
		Movement->bAlwaysCheckFloor = true;
	}
}

void AMyBondageLifeCharacter::ReleaseUnsupportedIdleLedge(float DeltaSeconds)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (GetLocalRole() <= ROLE_SimulatedProxy || bSitting || !HangingCableFurnitureKey.IsEmpty()
		|| !Movement->IsMovingOnGround() || !GetVelocity().IsNearlyZero(5.0)
		|| !GetPendingMovementInputVector().IsNearlyZero() || !GetCapsuleComponent()->IsQueryCollisionEnabled())
	{
		IdleLedgeCheckCountdown = 0.0f;
		return;
	}

	IdleLedgeCheckCountdown -= DeltaSeconds;
	if (IdleLedgeCheckCountdown > 0.0f)
	{
		return;
	}
	IdleLedgeCheckCountdown = 0.15f;

	FFindFloorResult Floor;
	Movement->FindFloor(GetActorLocation(), Floor, false);
	if (Floor.IsWalkableFloor() || Floor.HitResult.bStartPenetrating)
	{
		return;
	}

	FVector Outward = FVector::ZeroVector;
	if (Floor.bBlockingHit && Floor.HitResult.ImpactNormal.Dot(-Movement->GetGravityDirection()) >= Movement->GetWalkableFloorZ())
	{
		Outward = Movement->ProjectToGravityFloor(GetActorLocation() - Floor.HitResult.ImpactPoint).GetSafeNormal();
	}
	Movement->SetMovementMode(MOVE_Falling);
	// Start the slide away from the edge when the capsule still touches its top.
	Movement->Velocity += Outward * 55.0f;
}

void AMyBondageLifeCharacter::ApplyRestraintMovementLimits()
{
	ApplyMoveSpeed();

	// CantMove also stops the camera/character from turning: drop look input on the owner.
	if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetController()))
	{
		PC->SetRestraintMovementBlocked(bCantMove || bElectricStunned);
	}
}

void AMyBondageLifeCharacter::RefreshElectricShockTimer()
{
	if (!HasAuthority() || !GetWorld())
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(ElectricShockTimer);
	if (RestraintElecTotal <= 0.0f)
	{
		return;
	}

	// 60 / Elec 总和；最快 5 秒一次。
	const float Interval = FMath::Max(5.0f, 60.0f / RestraintElecTotal);
	GetWorldTimerManager().SetTimer(ElectricShockTimer, this, &ThisClass::TriggerElectricShock, Interval, true);
	UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: electric total %.2f, shock interval %.2fs."),
		RestraintElecTotal, Interval);
}

void AMyBondageLifeCharacter::TriggerElectricShock()
{
	if (!HasAuthority() || RestraintElecTotal <= 0.0f)
	{
		return;
	}
	ApplyElectricShock();
}

void AMyBondageLifeCharacter::ForceElectricShock()
{
	if (!HasAuthority())
	{
		return;
	}
	ApplyElectricShock();
}

void AMyBondageLifeCharacter::ApplyElectricShock()
{
	if (!HasAuthority())
	{
		return;
	}

	bElectricStunned = true;
	ApplyRestraintMovementLimits();
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}

	// 服务器状态已经包含家具占用；主机本人的本地状态作为兜底。
	bool bSkipMontage = !HangingCableFurnitureKey.IsEmpty();
	if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetController()))
	{
		bSkipMontage |= PC->IsLocalController() && PC->IsInFurnitureInteraction();
	}

	MulticastElectricShock(bSkipMontage);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ElectricShockEndTimer);
		World->GetTimerManager().SetTimer(ElectricShockEndTimer, this,
			&ThisClass::EndElectricShock, 2.0f, false);
	}
}

bool AMyBondageLifeCharacter::HasRunningGearThreeElectricToy() const
{
	for (int32 Index = 0; Index < RestraintItemIds.Num(); ++Index)
	{
		const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(RestraintItemIds[Index]);
		if (!Item || !Item->IsElectricToy())
		{
			continue;
		}
		const int32 Slot = RestraintSlots.IsValidIndex(Index) ? RestraintSlots[Index] : Item->Slot;
		if (IsRestraintSlotIgnored(Slot))
		{
			continue;
		}
		const int32 CurrentGear = FMath::Clamp(
			RestraintGears.IsValidIndex(Index) ? RestraintGears[Index] : 1,
			1, Item->GetEffectiveMaxGear());
		const bool bIsOn = !RestraintOnStates.IsValidIndex(Index) || RestraintOnStates[Index] != 0;
		if (bIsOn && CurrentGear >= 3 && Item->GetElecForGear(CurrentGear) > 0.0f)
		{
			return true;
		}
	}
	return false;
}

void AMyBondageLifeCharacter::EndElectricShock()
{
	if (!HasAuthority())
	{
		return;
	}

	bElectricStunned = false;
	ApplyRestraintMovementLimits();
}

void AMyBondageLifeCharacter::OnRep_ElectricStunned()
{
	if (bElectricStunned)
	{
		if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetController()))
		{
			if (PC->IsLocalController())
			{
				PC->InterruptStruggleForElectric();
			}
		}
	}

	ApplyRestraintMovementLimits();

	if (bElectricStunned)
	{
		if (UCharacterMovementComponent* Movement = GetCharacterMovement())
		{
			Movement->StopMovementImmediately();
		}
	}
}

void AMyBondageLifeCharacter::MulticastElectricShock_Implementation(bool bSkipMontage)
{
	AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(GetController());
	if (PC && PC->IsLocalController())
	{
		// 先打断挣扎，再播放电击蒙太奇，避免挣扎结束时把新动画状态清掉。
		PC->InterruptStruggleForElectric();
	}

	if (ElectricShockCue)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ElectricShockCue, GetActorLocation());
	}

	const bool bLocalFurniture = PC && PC->IsLocalController() && PC->IsInFurnitureInteraction();
	if (!bSkipMontage && !bLocalFurniture && ElectricShockMontage)
	{
		// 走 Emote 通道，确保动画蓝图中 EmoteAnmi 的槽位处于激活状态。
		PlayEmote(ElectricShockMontage, false, FString());
	}

	if (PC && PC->IsLocalController())
	{
		// 随后保持 2 秒不能移动。
		PC->SetRestraintMovementBlocked(true);
	}
}

void AMyBondageLifeCharacter::ApplyRestraintGearMorphs()
{
	for (const TPair<int32, TObjectPtr<USkeletalMeshComponent>>& Pair : RestraintComponentsBySlot)
	{
		USkeletalMeshComponent* Component = Pair.Value;
		if (!Component)
		{
			continue;
		}

		const int32 Index = RestraintSlots.IndexOfByKey(Pair.Key);
		const FMyBondageLifeRestraintItem* Item = (Index != INDEX_NONE && RestraintItemIds.IsValidIndex(Index))
			? FMyBondageLifeRestraintCatalog::Find(RestraintItemIds[Index]) : nullptr;
		int32 Gear = (Index != INDEX_NONE && RestraintGears.IsValidIndex(Index)) ? RestraintGears[Index] : 1;
		Gear = FMath::Clamp(Gear, 1, Item ? Item->GetEffectiveMaxGear() : 3);

		// Gear_1 / Gear_2 的组合规则（1颗/3颗/5颗 分别就是 1档/2档/3档）：
		//   1 档 -> Gear_1=1, Gear_2=0
		//   2 档 -> Gear_1=0, Gear_2=1
		//   3 档 -> Gear_1=0, Gear_2=0
		const FName Gear1Name(TEXT("Gear_1"));
		const FName Gear2Name(TEXT("Gear_2"));
		if (Component->FindMorphTarget(Gear1Name) || Component->FindMorphTarget(Gear2Name))
		{
			Component->SetMorphTarget(Gear1Name, Gear == 1 ? 1.0f : 0.0f, false);
			Component->SetMorphTarget(Gear2Name, Gear == 2 ? 1.0f : 0.0f, false);
			continue;
		}

		// 备用约定：存在单个名为 Gear 的形态键时，按 1/2/3 档写入对应数值。
		const FName GearName(TEXT("Gear"));
		if (Component->FindMorphTarget(GearName))
		{
			Component->SetMorphTarget(GearName, static_cast<float>(Gear), false);
		}
	}
}

void AMyBondageLifeCharacter::UpdateRestraintSoundTimers(float DeltaSeconds)
{
	if (!HasAuthority() || RestraintSoundTimers.IsEmpty())
	{
		return;
	}

	for (FMyBondageLifeRestraintSoundTimer& Timer : RestraintSoundTimers)
	{
		if (Timer.Interval <= 0.0f || Timer.SoundPath.IsEmpty())
		{
			continue;
		}
		Timer.Remaining -= DeltaSeconds;
		while (Timer.Remaining <= 0.0f)
		{
			MulticastPlayRestraintSound(Timer.SoundPath);
			Timer.Remaining += Timer.Interval;
		}
	}
}

void AMyBondageLifeCharacter::MulticastPlayRestraintSound_Implementation(const FString& SoundPath)
{
	if (SoundPath.IsEmpty())
	{
		return;
	}

	if (USoundCue* Cue = LoadObject<USoundCue>(nullptr, *SoundPath))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Cue, GetActorLocation());
	}
}

void AMyBondageLifeCharacter::ApplyBlindEffect(float InDeltaTime)
{
	if (!IsLocallyControlled())
	{
		return;
	}

	UCameraComponent* Camera = FindComponentByClass<UCameraComponent>();
	if (!Camera)
	{
		return;
	}

	const float Target = static_cast<float>(GetBlindLevel());
	BlindVisualLevel = FMath::FInterpTo(BlindVisualLevel, Target, InDeltaTime, 5.0f);
	LibidoVisualLevel = FMath::FInterpTo(LibidoVisualLevel, static_cast<float>(LibidoScreenLevel), InDeltaTime, 4.0f);

	// 状态没变化就不每帧写后处理（省 CPU）。
	// 蒙眼期间必须每帧刷新相机参数（镜头晃动/移动时球心不能漂移），所以只在未蒙眼时提前返回。
	if (BlindVisualLevel <= 0.01f && FMath::IsNearlyEqual(BlindVisualLevel, LastAppliedBlind) &&
		FMath::IsNearlyEqual(LibidoVisualLevel, LastAppliedLibido))
	{
		return;
	}
	LastAppliedBlind = BlindVisualLevel;
	LastAppliedLibido = LibidoVisualLevel;

	FPostProcessSettings& PP = Camera->PostProcessSettings;
	const bool bActive = BlindVisualLevel > 0.01f || LibidoVisualLevel > 0.01f;
	const bool bBlind  = BlindVisualLevel > 0.01f;
	const bool bLibido = LibidoVisualLevel > 0.01f;

	// 蒙眼与性欲是两套效果，叠在同一台相机上：
	//  · 暗角颜色：蒙眼优先保持黑色（不会因为性欲变粉而变亮），只有单纯性欲时才用粉色；
	//  · 性欲的粉色主要通过 SceneColorTint + 额外暗角强度体现，两者可同时可见。
	PP.bOverride_VignetteIntensity = bActive;
	// 蒙眼改用「深度遮罩」：只看得见周围若干米，远处全黑；暗角只保留适度边框。
	PP.VignetteIntensity = 2.4f * BlindVisualLevel + 2.2f * LibidoVisualLevel;

	PP.bOverride_VignetteColor = bActive;
	PP.VignetteColor = bBlind ? FLinearColor(0.0f, 0.0f, 0.0f) : FLinearColor(1.0f, 0.68f, 0.84f);

	if (bBlind)
	{
		if (!BlindDepthMID)
		{
			if (UMaterialInterface* BlindMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Effects/M_BlindSphereFade.M_BlindSphereFade")))
			{
				BlindDepthMID = UMaterialInstanceDynamic::Create(BlindMat, this);
				UE_LOG(LogMyBondageLife, Log, TEXT("Blind: material loaded=%s"), BlindDepthMID ? TEXT("ok") : TEXT("null"));
			}
		}

		if (BlindDepthMID && Camera)
		{
			// 世界空间球体：以角色为圆心，只渲染半径内，之外全黑。
			const FVector CamLocation = Camera->GetComponentLocation();
			const FVector ToCharacter = GetActorLocation() - CamLocation;
			const float SemiFovRad = FMath::DegreesToRadians(Camera->FieldOfView * 0.5f);

			int32 ViewX = 0;
			int32 ViewY = 0;
			if (APlayerController* PC = Cast<APlayerController>(GetController()))
			{
				PC->GetViewportSize(ViewX, ViewY);
			}
			const float Aspect = (ViewX > 0 && ViewY > 0) ? static_cast<float>(ViewX) / static_cast<float>(ViewY) : 1.7778f;

			BlindDepthMID->SetScalarParameterValue(TEXT("TanHalfFov"), FMath::Tan(SemiFovRad));
			BlindDepthMID->SetScalarParameterValue(TEXT("Aspect"), Aspect);
			BlindDepthMID->SetScalarParameterValue(TEXT("CharX"), FVector::DotProduct(ToCharacter, Camera->GetRightVector()));
			BlindDepthMID->SetScalarParameterValue(TEXT("CharY"), FVector::DotProduct(ToCharacter, Camera->GetUpVector()));
			BlindDepthMID->SetScalarParameterValue(TEXT("CharDepth"), FVector::DotProduct(ToCharacter, Camera->GetForwardVector()));

			const float Radius = FMath::Clamp(175.0f - 25.0f * BlindVisualLevel, 60.0f, 180.0f);
			BlindDepthMID->SetScalarParameterValue(TEXT("MinVisibility"), FMath::Clamp(0.16f - 0.03f * BlindVisualLevel, 0.05f, 0.18f));
			if (!bBlindDepthAdded) { UE_LOG(LogMyBondageLife, Log, TEXT("Blind: blendable added (Final material), radius=%.0f"), Radius); }
			if (!bBlindDepthAdded)
			{
				PP.AddBlendable(BlindDepthMID, 1.0f);
				bBlindDepthAdded = true;
			}
		}

		// 雾：让黑幕边缘更自然（本地生成，仅自己可见）。
		if (!BlindFogActor.IsValid())
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			BlindFogActor = GetWorld() ? GetWorld()->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), GetActorLocation(), FRotator::ZeroRotator, SpawnParams) : nullptr;
		}
		if (UExponentialHeightFogComponent* FogComp = BlindFogActor.IsValid() ? BlindFogActor->GetComponent() : nullptr)
		{
			FogComp->SetFogDensity(2.6f * BlindVisualLevel);
			FogComp->SetFogHeightFalloff(0.02f);
			FogComp->SetFogInscatteringColor(FLinearColor(0.0f, 0.0f, 0.0f));
			FogComp->SetStartDistance(0.0f);
			FogComp->SetVolumetricFog(false);
		}
	}
	else
	{
		if (BlindFogActor.IsValid())
		{
			BlindFogActor->Destroy();
			BlindFogActor = nullptr;
		}
		if (bBlindDepthAdded && BlindDepthMID)
		{
			PP.RemoveBlendable(BlindDepthMID);
			bBlindDepthAdded = false;
		}
	}

	PP.bOverride_AutoExposureBias = bActive;
	PP.AutoExposureBias = -0.55f * BlindVisualLevel;

	PP.bOverride_DepthOfFieldFstop = bBlind;
	PP.DepthOfFieldFstop = FMath::Max(0.45f, 2.4f - 0.5f * BlindVisualLevel);

	PP.bOverride_DepthOfFieldFocalDistance = bBlind;
	PP.DepthOfFieldFocalDistance = 320.0f;

	PP.bOverride_DepthOfFieldSensorWidth = bBlind;
	PP.DepthOfFieldSensorWidth = 24.0f;

	// 性欲的粉色染色：越强越明显（不影响蒙眼的黑色暗角）。
	PP.bOverride_SceneColorTint = bLibido;
	PP.SceneColorTint = FLinearColor::LerpUsingHSV(FLinearColor::White, FLinearColor(1.0f, 0.84f, 0.93f), FMath::Clamp(LibidoVisualLevel * 0.5f, 0.0f, 1.0f));

}
void AMyBondageLifeCharacter::ApplyBodyPartHiding()
{
	USkeletalMeshComponent* MeshComponent = GetMesh();
	if (!MeshComponent)
	{
		return;
	}

	// 透明材质（工程里创建：/Game/Effects/M_HiddenBodyPart）
	if (!HiddenBodyMaterial)
	{
		UMaterialInterface* BaseMaterial = LoadObject<UMaterialInterface>(
			nullptr, TEXT("/Game/Effects/M_HiddenBodyPart.M_HiddenBodyPart"));
		if (BaseMaterial)
		{
			HiddenBodyMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
		}
	}

	// 先恢复所有已替换的槽位，再按当前生效的集合重新隐藏。
	// 彻底重绘：按"网格资产材质顺序"逐个槽位恢复（GetMaterialSlotNames 的顺序不一定等于材质索引）。
	const USkeletalMesh* BodyAsset = MeshComponent->GetSkeletalMeshAsset();
	if (BodyAsset)
	{
		const TArray<FSkeletalMaterial>& AssetMaterials = BodyAsset->GetMaterials();
		for (int32 MaterialIndex = 0; MaterialIndex < AssetMaterials.Num(); ++MaterialIndex)
		{
			// 只还原"当前仍是透明材质"的槽位，避免把肤色/染色等运行时材质覆盖掉。
			if (MeshComponent->GetMaterial(MaterialIndex) != HiddenBodyMaterial) { continue; }
			const FName SlotName = AssetMaterials[MaterialIndex].MaterialSlotName;
			UMaterialInterface* Visible = nullptr;
			if (const TObjectPtr<UMaterialInterface>* SkinMaterial = SkinBodyMaterials.Find(SlotName))
			{
				Visible = *SkinMaterial;
			}
			else
			{
				Visible = AssetMaterials[MaterialIndex].MaterialInterface;
			}
			if (Visible && Visible != HiddenBodyMaterial)
			{
				MeshComponent->SetMaterial(MaterialIndex, Visible);
			}
		}
	}
	OriginalBodyMaterials.Reset();
	OriginalBodyMaterials.Reset();

	if (!HiddenBodyMaterial)
	{
		return;
	}

	// 按槽位计算：穿了带 IgnoreOutfitHide 的拘束时，忽略对应衣物槽的 HideBodyParts。
	TSet<FName> AllParts = RestraintHiddenParts;
	// 直接从当前穿着的衣物重建（不依赖 ApplyOutfits 的缓存），避免脱/穿后状态过期。
	TMap<int32, TArray<FName>> SlotHidePartsNow;
	for (const FName& OutfitId : OutfitItemIds)
	{
		if (const FMyBondageLifeOutfitItem* OutfitItem = FMyBondageLifeOutfitCatalog::Find(OutfitId))
		{
			TArray<FName>& Parts = SlotHidePartsNow.FindOrAdd(OutfitItem->Slot);
			for (const FString& HidePart : OutfitItem->HideBodyParts) { Parts.AddUnique(FName(*HidePart)); }
		}
	}
	for (const TPair<int32, TArray<FName>>& SlotEntry : SlotHidePartsNow)
	{
		bool bIgnore = false;
		for (const FName& RestraintId : RestraintItemIds)
		{
			if (const FMyBondageLifeRestraintItem* RestraintItem = FMyBondageLifeRestraintCatalog::Find(RestraintId))
			{
				if (RestraintItem->IgnoreOutfitHideSlots.Contains(static_cast<uint8>(SlotEntry.Key))) { bIgnore = true; break; }
			}
		}
		if (bIgnore) { continue; }
		for (const FName& Part : SlotEntry.Value) { AllParts.Add(Part); }
	}


	// 头发是独立组件（HairComponent），不在身体材质槽里：HideBodyParts 含 hair 时单独隐藏它。
	bHairHiddenByOutfit = false;
	for (const FName& Part : AllParts)
	{
		if (Part.ToString().Equals(TEXT("hair"), ESearchCase::IgnoreCase)) { bHairHiddenByOutfit = true; break; }
	}
	if (HairComponent)
	{
		HairComponent->SetVisibility(!bHairHiddenByOutfit, true);
		HairComponent->SetHiddenInGame(bHairHiddenByOutfit, true);
	}

	for (const FName& PartName : AllParts)
	{
		const int32 MaterialIndex = MeshComponent->GetMaterialIndex(PartName);
		if (MaterialIndex == INDEX_NONE)
		{
			continue;
		}

		// 只缓存"可见材质"：已经隐藏过的槽位不要用透明材质覆盖缓存，否则恢复后仍是透明。
		UMaterialInterface* CurrentMaterial = MeshComponent->GetMaterial(MaterialIndex);
		if (CurrentMaterial && CurrentMaterial != HiddenBodyMaterial)
		{
			OriginalBodyMaterials.Add(PartName, CurrentMaterial);
		}
		MeshComponent->SetMaterial(MaterialIndex, HiddenBodyMaterial);

		UE_LOG(LogMyBondageLife, Verbose, TEXT("Hide: %s -> material %d"), *PartName.ToString(), MaterialIndex);
	}

	// 对所有衣物网格：同名材质槽（如 socks 的 sock1/sock2）也一起隐藏/恢复。
	{
		// 衣物材质槽同样要排除被 IgnoreOutfitHide 的衣物槽（AllParts 已完成过滤）。
		if (HiddenBodyMaterial)
		{
			for (const TPair<int32, TObjectPtr<USkeletalMeshComponent>>& OutfitPair : OutfitComponents)
			{
				USkeletalMeshComponent* OutfitMesh = OutfitPair.Value;
				if (!OutfitMesh || !OutfitMesh->GetSkeletalMeshAsset()) { continue; }

				TArray<TObjectPtr<UMaterialInterface>>* BaseMats = OutfitBaseMaterials.Find(OutfitMesh);
				if (!BaseMats)
				{
					TArray<TObjectPtr<UMaterialInterface>> Cached;
					for (int32 MatIndex = 0; MatIndex < OutfitMesh->GetNumMaterials(); ++MatIndex)
					{
						Cached.Add(OutfitMesh->GetMaterial(MatIndex));
					}
					BaseMats = &OutfitBaseMaterials.Add(OutfitMesh, MoveTemp(Cached));
				}

				TArray<FName> SlotNames;
				SlotNames = OutfitMesh->GetMaterialSlotNames();
				const int32 NumMats = OutfitMesh->GetNumMaterials();
				for (int32 MatIndex = 0; MatIndex < NumMats && MatIndex < BaseMats->Num(); ++MatIndex)
				{
					const FName SlotName = SlotNames.IsValidIndex(MatIndex) ? SlotNames[MatIndex] : NAME_None;
					const TSet<FName>* OwnParts = OutfitComponentHideParts.Find(OutfitMesh);
					const bool bHidesItself = OwnParts && OwnParts->Contains(SlotName);
					// 只隐藏"其他衣物"的同名槽，自己的槽不隐藏（bHidesItself）。
				const bool bHideSlot = AllParts.Contains(SlotName) && !bHidesItself;
					if (SlotName.ToString().Contains(TEXT("sock"), ESearchCase::IgnoreCase))
					{
						FString OwnList;
						if (OwnParts) { for (const FName& P : *OwnParts) { OwnList += P.ToString() + TEXT(","); } }
					}
					if (bHideSlot)
					{
						// 先记录可见材质再替换，避免把透明材质写进基础材质缓存。
						UMaterialInterface* VisibleMaterial = OutfitMesh->GetMaterial(MatIndex);
						if (BaseMats && BaseMats->IsValidIndex(MatIndex) && VisibleMaterial && VisibleMaterial != HiddenBodyMaterial.Get())
						{
							(*BaseMats)[MatIndex] = VisibleMaterial;
						}
						OutfitMesh->SetMaterial(MatIndex, HiddenBodyMaterial.Get());
					}
					else if (OutfitMesh->GetMaterial(MatIndex) == HiddenBodyMaterial.Get())
					{
						// 只恢复被隐藏过的槽，避免覆盖颜色动态材质。
						OutfitMesh->SetMaterial(MatIndex, (*BaseMats)[MatIndex].Get());
					}
					if (bHideSlot)
					{
					}
				}
			}
		}
	}

	// 恢复隐藏后重新应用染色，避免恢复成原始材质。
	ApplyOutfitColors();
}

// ---------------------------------------------------------------------------
// Outfits
// ---------------------------------------------------------------------------

void AMyBondageLifeCharacter::SetOutfits(const TArray<int32>& InSlots, const TArray<FName>& InItems)
{
	if (OutfitSlots == InSlots && OutfitItemIds == InItems)
	{
		return;
	}

	OutfitSlots = InSlots;
	OutfitItemIds = InItems;
	ApplyOutfits();
}

void AMyBondageLifeCharacter::OnRep_Outfits()
{
	ApplyOutfits();
}

void AMyBondageLifeCharacter::ApplyOutfits()
{
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh)
	{
		return;
	}

	OnVisualRefreshStarted.Broadcast();

	// 现有衣物组件（槽位 -> 组件）
	static const FName OutfitComponentTag(TEXT("OutfitPart"));

	TArray<USkeletalMeshComponent*> Existing;
	GetComponents<USkeletalMeshComponent>(Existing);
	for (USkeletalMeshComponent* Component : Existing)
	{
		if (Component && Component->ComponentHasTag(OutfitComponentTag))
		{
			Component->DestroyComponent();
		}
	}

	float FeetOffset = 0.0f;
	OutfitHiddenParts.Reset();
	OutfitHiddenPartsBySlot.Reset();
	OutfitBaseMaterials.Reset();
	OutfitComponents.Reset();
	OutfitComponentHideParts.Reset();

	// 已穿戴拘束的 IgnoreOutfitHide：这些衣物槽不隐藏身体。
	TSet<int32> IgnoredOutfitHideSlots;
	for (const FName& RestraintId : RestraintItemIds)
	{
		if (const FMyBondageLifeRestraintItem* RestraintItem = FMyBondageLifeRestraintCatalog::Find(RestraintId))
		{
			for (const uint8 SlotValue : RestraintItem->IgnoreOutfitHideSlots) { IgnoredOutfitHideSlots.Add(SlotValue); }
		}
	}
	if (IgnoredOutfitHideSlots.Num() > 0)
	{
		FString SlotText;
		for (const int32 SlotValue : IgnoredOutfitHideSlots) { SlotText += FString::Printf(TEXT("%d,"), SlotValue); }
		UE_LOG(LogMyBondageLife, Log, TEXT("Restraint: IgnoreOutfitHide slots=[%s]"), *SlotText);
	}

	for (int32 Index = 0; Index < OutfitItemIds.Num(); ++Index)
	{
		const FMyBondageLifeOutfitItem* Item = FMyBondageLifeOutfitCatalog::Find(OutfitItemIds[Index]);
		if (!Item)
		{
			// The packaged catalog is loaded synchronously. Retrying an unknown ID
			// only rebuilds the outfit and schedules more timers for each missing row.
			UE_LOG(LogMyBondageLife, Warning, TEXT("Outfit: skipping item '%s' absent from the local catalog."), *OutfitItemIds[Index].ToString());
			continue;
		}

		USkeletalMesh* MeshAsset = Item->Mesh.LoadSynchronous();
		if (!MeshAsset)
		{
			continue;
		}

		FeetOffset += Item->FeetOffset;

		TArray<FName> SlotHideParts;
		for (const FString& HidePart : Item->HideBodyParts) { SlotHideParts.Add(FName(*HidePart)); }
		OutfitHiddenPartsBySlot.Add(Item->Slot, SlotHideParts);
		if (!IgnoredOutfitHideSlots.Contains(Item->Slot))
		{
			for (const FName& HidePart : SlotHideParts) { OutfitHiddenParts.Add(HidePart); }
		}

		USkeletalMeshComponent* Component = NewObject<USkeletalMeshComponent>(this);
		if (!Component)
		{
			continue;
		}

		Component->ComponentTags.Add(OutfitComponentTag);
		Component->SetSkeletalMeshAsset(MeshAsset);
		Component->SetupAttachment(BodyMesh);
		Component->RegisterComponent();
		Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Component->SetCollisionProfileName(TEXT("CharacterMesh"));

		Component->SetGenerateOverlapEvents(false);
		// 注册到槽位表（隐藏/恢复逻辑依赖这张表）。
		{
			const int32 WornSlotIndex = OutfitSlots.IsValidIndex(Index) ? OutfitSlots[Index] : Item->Slot;
			OutfitComponents.Add(WornSlotIndex, Component);

			TArray<TObjectPtr<UMaterialInterface>> InitialMats;
			for (int32 MatIndex = 0; MatIndex < Component->GetNumMaterials(); ++MatIndex)
			{
				InitialMats.Add(Component->GetMaterial(MatIndex));
			}
			OutfitBaseMaterials.Add(Component, MoveTemp(InitialMats));

			TSet<FName> OwnParts;
			for (const FString& HidePart : Item->HideBodyParts) { OwnParts.Add(FName(*HidePart)); }
			OutfitComponentHideParts.Add(Component, MoveTemp(OwnParts));
		}

		// 同骨骼：跟随身体动画；否则挂到同名 socket。
		const USkeletalMesh* BodyAsset = BodyMesh->GetSkeletalMeshAsset();
		const bool bSameSkeleton = BodyAsset && MeshAsset->GetSkeleton() == BodyAsset->GetSkeleton();
		if (bSameSkeleton)
		{
			Component->SetMasterPoseComponent(BodyMesh);
		}
		else
		{
			Component->AttachToComponent(BodyMesh,
				FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		}
	}

	OutfitFeetOffset = FeetOffset;
	RefreshMeshPlacement();
	ApplySkin();
	ApplyBodyPartHiding();
	OnVisualRefreshFinished.Broadcast();
	// 避免拿到隐藏逻辑写入的透明材质。
}

// ---------------------------------------------------------------------------
// Hand item
// ---------------------------------------------------------------------------

void AMyBondageLifeCharacter::OnRep_HandItem()
{
	ApplyHandItem();
}

void AMyBondageLifeCharacter::SetHandItem(FName InItemId)
{
	if (HandItemId == InItemId)
	{
		return;
	}

	HandItemId = InItemId;
	ApplyHandItem();
	if (HasAuthority())
	{
		ForceNetUpdate();
	}
}

void AMyBondageLifeCharacter::ApplyHandItem()
{
	if (HandItemComponent)
	{
		HandItemComponent->DestroyComponent();
		HandItemComponent = nullptr;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HandItemInteractionResetTimer);
	}
	HandItemInteractionType = 0;
	bHandItemInteractionApplied = false;
	bHandItemInteractionPropertyWarned = false;
	SetInHandItemAnimFlag(!HandItemId.IsNone());
	RefreshHandItemHoldAnimation();

	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh || HandItemId.IsNone())
	{
		return;
	}

	const FMyBondageLifeHandItem* Item = FMyBondageLifeHandItemCatalog::Find(HandItemId);
	if (!Item)
	{
		return;
	}

	USkeletalMesh* MeshAsset = Item->ItemMesh.LoadSynchronous();
	if (!MeshAsset)
	{
		return;
	}

	USkeletalMeshComponent* Component = NewObject<USkeletalMeshComponent>(this);
	if (!Component)
	{
		return;
	}

	Component->ComponentTags.Add(TEXT("HandItemPart"));
	Component->SetSkeletalMeshAsset(MeshAsset);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetupAttachment(BodyMesh, FName(TEXT("hand_item")));

	// The item's anim blueprint follows the importer convention
	// "<Skeleton>_AnimBlueprint" and exposes the InteractionType variable.
	UClass* AnimClass = nullptr;
	if (const USkeleton* Skeleton = MeshAsset->GetSkeleton())
	{
		const FString SkeletonPackage = Skeleton->GetOutermost()->GetName();
		const FString MeshPackage = MeshAsset->GetOutermost()->GetName();
		for (const FString& AnimPackage : { SkeletonPackage + TEXT("_AnimBlueprint"), MeshPackage + TEXT("_AnimBlueprint") })
		{
			const FString ClassName = FPaths::GetBaseFilename(AnimPackage) + TEXT("_C");
			AnimClass = LoadClass<UAnimInstance>(nullptr, *(AnimPackage + TEXT(".") + ClassName));
			if (AnimClass)
			{
				break;
			}
		}
	}
	if (AnimClass)
	{
		Component->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		Component->SetAnimInstanceClass(AnimClass);
	}
	else
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("HandItem: no AnimBlueprint found for '%s'."), *HandItemId.ToString());
	}
	Component->RegisterComponent();

	HandItemComponent = Component;
	ApplyHandItemInteractionType(0);
	UE_LOG(LogMyBondageLife, Log, TEXT("HandItem: applied '%s' AnimBP=%s."),
		*HandItemId.ToString(), AnimClass ? *AnimClass->GetName() : TEXT("none"));
}

void AMyBondageLifeCharacter::SetInHandItemAnimFlag(bool bActive)
{
	bInHandItemAnimFlag = bActive;
	InHandItemAnimFlagRetries = 0;
	ApplyInHandItemAnimFlag();
}

void AMyBondageLifeCharacter::ApplyInHandItemAnimFlag()
{
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Anim)
	{
		if (FBoolProperty* FlagProperty = FindFProperty<FBoolProperty>(
			Anim->GetClass(), TEXT("InHandItem")))
		{
			FlagProperty->SetPropertyValue_InContainer(Anim, bInHandItemAnimFlag);
			return;
		}
	}

	// AnimBP / 变量可能晚一点才就绪，短时间重试几次。
	if (InHandItemAnimFlagRetries < 20 && GetWorld())
	{
		++InHandItemAnimFlagRetries;
		FTimerHandle RetryHandle;
		GetWorld()->GetTimerManager().SetTimer(RetryHandle,
			FTimerDelegate::CreateWeakLambda(this, [this]() { ApplyInHandItemAnimFlag(); }), 0.1f, false);
	}
}

void AMyBondageLifeCharacter::RefreshHandItemHoldAnimation()
{
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	UAnimMontage* Desired = nullptr;
	if (!HandItemId.IsNone())
	{
		if (const FMyBondageLifeHandItem* Item = FMyBondageLifeHandItemCatalog::Find(HandItemId))
		{
			Desired = Item->HandAnimation.LoadSynchronous();
		}
	}

	if (HandItemHoldMontage == Desired)
	{
		if (!Desired || (Anim && Anim->Montage_IsPlaying(Desired)))
		{
			return;
		}
	}
	else if (Anim && HandItemHoldMontage && Anim->Montage_IsPlaying(HandItemHoldMontage))
	{
		Anim->Montage_Stop(0.15f, HandItemHoldMontage);
	}

	HandItemHoldMontage = Desired;
	if (Anim && Desired)
	{
		Anim->Montage_Play(Desired, 1.0f, EMontagePlayReturnType::MontageLength, 0.0f, false);
		if (Desired->CompositeSections.Num() > 0)
		{
			const FName SectionName = Desired->CompositeSections.Last().SectionName;
			Anim->Montage_SetNextSection(SectionName, SectionName, Desired);
		}
	}
}

void AMyBondageLifeCharacter::UpdateEmojiFaceAnimation(float DeltaSeconds)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	EmojiFaceCheckAccumulator += DeltaSeconds;
	if (EmojiFaceCheckAccumulator < 0.05f)
	{
		return;
	}
	EmojiFaceCheckAccumulator = 0.0f;

	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim)
	{
		CurrentEmojiFaceMontage = nullptr;
		return;
	}

	UAnimMontage* Desired = FindDesiredEmojiFaceMontage();
	if (Desired == CurrentEmojiFaceMontage)
	{
		if (Desired && !Anim->Montage_IsPlaying(Desired))
		{
			StartEmojiFaceMontage(Desired);
		}
		return;
	}

	StopEmojiFaceMontage();
	if (Desired)
	{
		StartEmojiFaceMontage(Desired);
	}
}

UAnimMontage* AMyBondageLifeCharacter::FindDesiredEmojiFaceMontage()
{
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim)
	{
		return nullptr;
	}

	// A body animation can be played by a montage (for example the struggle montages).
	for (FAnimMontageInstance* Instance : Anim->MontageInstances)
	{
		if (!Instance || !Instance->Montage || !Instance->IsActive())
		{
			continue;
		}
		const float Position = Instance->GetPosition();
		for (const FSlotAnimationTrack& Track : Instance->Montage->SlotAnimTracks)
		{
			for (const FAnimSegment& Segment : Track.AnimTrack.AnimSegments)
			{
				if (!Segment.IsInRange(Position))
				{
					continue;
				}
				const UAnimSequence* BodySequence = Cast<UAnimSequence>(Segment.GetAnimReference().Get());
				if (!BodySequence)
				{
					continue;
				}
				if (const FMyBondageLifeEmojiItem* Item = FMyBondageLifeEmojiCatalog::FindByBodySequence(BodySequence))
				{
					return Item->FaceAnmi.LoadSynchronous();
				}
			}
		}
	}

	// State machine animations live in state graphs, which are not listed in
	// GetGraphAssetPlayerInformation(). Query the current state directly.
	if (const IAnimClassInterface* AnimClass = IAnimClassInterface::GetFromClass(Anim->GetClass()))
	{
		const TArray<FStructProperty*>& NodeProperties = AnimClass->GetAnimNodeProperties();
		for (int32 NodePropertyIndex = 0; NodePropertyIndex < NodeProperties.Num(); ++NodePropertyIndex)
		{
			const FStructProperty* NodeProperty = NodeProperties[NodePropertyIndex];
			if (!NodeProperty || !NodeProperty->Struct
				|| !NodeProperty->Struct->IsChildOf(FAnimNode_StateMachine::StaticStruct()))
			{
				continue;
			}
			const int32 MachineIndex = NodeProperties.Num() - 1 - NodePropertyIndex;
			const FAnimNode_StateMachine* Machine = Anim->GetStateMachineInstance(MachineIndex);
			if (!Machine)
			{
				continue;
			}
			const int32 StateIndex = Machine->GetCurrentState();
			if (StateIndex < 0)
			{
				continue;
			}
			const FAnimNode_AssetPlayerRelevancyBase* Player =
				Anim->GetRelevantAssetPlayerInterfaceFromState(MachineIndex, StateIndex);
			if (!Player)
			{
				continue;
			}
			const UAnimSequence* BodySequence = Cast<UAnimSequence>(Player->GetAnimAsset());
			if (!BodySequence)
			{
				continue;
			}
			if (const FMyBondageLifeEmojiItem* Item = FMyBondageLifeEmojiCatalog::FindByBodySequence(BodySequence))
			{
				return Item->FaceAnmi.LoadSynchronous();
			}
		}
	}

	// Direct asset players outside state graphs (root graph / anim layers).
	if (const IAnimClassInterface* AnimClass = IAnimClassInterface::GetFromClass(Anim->GetClass()))
	{
		for (const TPair<FName, FGraphAssetPlayerInformation>& Graph : AnimClass->GetGraphAssetPlayerInformation())
		{
			for (const FAnimNode_AssetPlayerRelevancyBase* Player : Anim->GetInstanceRelevantAssetPlayers(Graph.Key))
			{
				if (!Player || Player->GetCachedBlendWeight() <= 0.01f)
				{
					continue;
				}
				const UAnimSequence* BodySequence = Cast<UAnimSequence>(Player->GetAnimAsset());
				if (!BodySequence)
				{
					continue;
				}
				if (const FMyBondageLifeEmojiItem* Item = FMyBondageLifeEmojiCatalog::FindByBodySequence(BodySequence))
				{
					return Item->FaceAnmi.LoadSynchronous();
				}
			}
		}
	}

	return nullptr;
}

void AMyBondageLifeCharacter::StartEmojiFaceMontage(UAnimMontage* FaceMontage)
{
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim || !FaceMontage)
	{
		return;
	}

	if (!Anim->Montage_IsPlaying(FaceMontage))
	{
		Anim->Montage_Play(FaceMontage, 1.0f, EMontagePlayReturnType::MontageLength, 0.0f, false);
	}
	if (FaceMontage->CompositeSections.Num() > 0)
	{
		const FName SectionName = FaceMontage->CompositeSections.Last().SectionName;
		Anim->Montage_SetNextSection(SectionName, SectionName, FaceMontage);
	}
	CurrentEmojiFaceMontage = FaceMontage;
}

void AMyBondageLifeCharacter::StopEmojiFaceMontage()
{
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && CurrentEmojiFaceMontage && Anim->Montage_IsPlaying(CurrentEmojiFaceMontage))
	{
		Anim->Montage_Stop(0.15f, CurrentEmojiFaceMontage);
	}
	CurrentEmojiFaceMontage = nullptr;
}

void AMyBondageLifeCharacter::ApplyHandItemInteractionType(int32 Type)
{
	if (!HandItemComponent)
	{
		return;
	}

	UAnimInstance* Anim = HandItemComponent->GetAnimInstance();
	if (!Anim)
	{
		return;
	}

	FProperty* Property = Anim->GetClass()->FindPropertyByName(TEXT("InteractionType"));
	if (!Property)
	{
		// Blueprint variable names can keep accidental leading/trailing spaces
		// (the whip AnimBP currently has "InteractionType ").
		for (TFieldIterator<FProperty> It(Anim->GetClass()); It; ++It)
		{
			FString PropertyName = It->GetName();
			PropertyName.TrimStartAndEndInline();
			if (PropertyName.Equals(TEXT("InteractionType"), ESearchCase::IgnoreCase))
			{
				Property = *It;
				break;
			}
		}
	}
	if (FIntProperty* IntProperty = CastField<FIntProperty>(Property))
	{
		IntProperty->SetPropertyValue_InContainer(Anim, Type);
		bHandItemInteractionApplied = true;
	}
	else if (FInt64Property* Int64Property = CastField<FInt64Property>(Property))
	{
		Int64Property->SetPropertyValue_InContainer(Anim, static_cast<int64>(Type));
		bHandItemInteractionApplied = true;
	}
	else if (FByteProperty* ByteProperty = CastField<FByteProperty>(Property))
	{
		ByteProperty->SetPropertyValue_InContainer(Anim, static_cast<uint8>(Type));
		bHandItemInteractionApplied = true;
	}
	else if (!bHandItemInteractionPropertyWarned)
	{
		bHandItemInteractionPropertyWarned = true;
		UE_LOG(LogMyBondageLife, Warning,
			TEXT("HandItem: AnimInstance %s has no integer InteractionType property."),
			Anim ? *Anim->GetClass()->GetName() : TEXT("none"));
	}
}

void AMyBondageLifeCharacter::ResetHandItemInteractionType()
{
	HandItemInteractionType = 0;
	bHandItemInteractionApplied = false;
	ApplyHandItemInteractionType(0);
}

void AMyBondageLifeCharacter::SetHandItemInteractionType(int32 Type, float Duration)
{
	HandItemInteractionType = Type;
	bHandItemInteractionApplied = false;
	if (Type != 0)
	{
		UE_LOG(LogMyBondageLife, Log, TEXT("HandItem: InteractionType=%d duration=%.2fs."), Type, Duration);
	}
	if (HandItemComponent)
	{
		ApplyHandItemInteractionType(Type);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HandItemInteractionResetTimer);
		if (Type != 0)
		{
			World->GetTimerManager().SetTimer(HandItemInteractionResetTimer, this,
				&AMyBondageLifeCharacter::ResetHandItemInteractionType, FMath::Max(0.1f, Duration), false);
		}
	}
}

void AMyBondageLifeCharacter::ServerPlayHandItemAction_Implementation(AMyBondageLifeCharacter* Target, int32 InteractionType)
{
	if (!HasAuthority() || !Target || Target == this)
	{
		return;
	}
	if (IsArmsRestrained() || IsRestraintLegActive())
	{
		return;
	}

	const FMyBondageLifeHandItem* Item = FMyBondageLifeHandItemCatalog::Find(HandItemId);
	if (!Item)
	{
		return;
	}
	const bool bLMBAction = (InteractionType == 1);
	const bool bRMBAction = (InteractionType == 2);
	if ((bLMBAction && !Item->bHasLMBAction) || (bRMBAction && !Item->bHasRMBAction) || (!bLMBAction && !bRMBAction))
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const float Now = World->GetTimeSeconds();
	if (LastHandItemActionTime >= 0.0f && (Now - LastHandItemActionTime) < 3.0f)
	{
		return;
	}
	if (FVector::Dist(GetActorLocation(), Target->GetActorLocation()) > Item->InteractionDistance)
	{
		return;
	}

	LastHandItemActionTime = Now;

	UAnimMontage* Montage = (bLMBAction ? Item->LMBAnimation : Item->RMBAnimation).LoadSynchronous();
	const FString MontagePath = Montage ? Montage->GetPathName() : FString();
	const float MontageLength = Montage ? FMath::Max(0.1f, Montage->GetPlayLength()) : 1.0f;
	MulticastPlayHandItemAction(MontagePath, InteractionType, MontageLength, Target);

	FString Tip = bLMBAction ? Item->LMBTipChat : Item->RMBTipChat;
	if (Tip.IsEmpty())
	{
		return;
	}

	auto ResolveName = [](const AMyBondageLifeCharacter* Character) -> FString
	{
		if (!Character)
		{
			return FString();
		}
		FString Name = Character->GetCharacterName().ToString();
		if (Name.IsEmpty())
		{
			Name = Character->GetAccountName();
		}
		if (Name.IsEmpty())
		{
			Name = Character->GetName();
		}
		return Name;
	};
	Tip = Tip.Replace(TEXT("{me}"), *ResolveName(this), ESearchCase::CaseSensitive);
	Tip = Tip.Replace(TEXT("{target}"), *ResolveName(Target), ESearchCase::CaseSensitive);

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (AMyBondageLifePlayerController* ChatPC = Cast<AMyBondageLifePlayerController>(It->Get()))
		{
			ChatPC->ClientReceiveRoomSystemMessage(Tip);
		}
	}
}

void AMyBondageLifeCharacter::MulticastPlayHandItemAction_Implementation(
	const FString& MontagePath, int32 InteractionType, float MontageLength, AMyBondageLifeCharacter* Target)
{
	if (Target && Target != this)
	{
		FVector Delta = Target->GetActorLocation() - GetActorLocation();
		Delta.Z = 0.0f;
		if (!Delta.IsNearlyZero())
		{
			SetActorRotation(FRotator(0.0f, Delta.Rotation().Yaw, 0.0f));
		}
	}

	if (!MontagePath.IsEmpty())
	{
		if (UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, *MontagePath))
		{
			PlayEmote(Montage, false, FString());
		}
	}
	SetHandItemInteractionType(InteractionType, MontageLength);
}

void AMyBondageLifeCharacter::ServerSetAccountName_Implementation(const FString& InAccount)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	AccountName = InAccount;
}
void AMyBondageLifeCharacter::RefreshMeshPlacement()
{
	const bool bApplyHeelOffset = !bSitting && !bEmoteIgnoreHeel && !bInPetMode && !bFurnitureIgnoreHeel;
	InHeel = bApplyHeelOffset && !FMath::IsNearlyZero(OutfitFeetOffset);

	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh || !bBasePoseCaptured)
	{
		return;
	}

	FVector Target = ReplicatedMeshRelativeLocation.IsZero() ? BaseMeshRelativeLocation : ReplicatedMeshRelativeLocation;
	if (bSitting)
	{
		Target.Z += SittingOffset / FMath::Max(GetActorScale3D().Z, 0.01);
	}
	else if (bApplyHeelOffset)
	{
		Target.Z += OutfitFeetOffset;
	}

	const FVector PreviousBase = GetBaseTranslationOffset();
	if (!PreviousBase.Equals(Target, 0.01))
	{
		// Keep the visual smoothing delta and give CharacterMovement the new rest offset.
		const FVector SmoothingDelta = GetLocalRole() == ROLE_SimulatedProxy
			? BodyMesh->GetRelativeLocation() - PreviousBase : FVector::ZeroVector;
		CacheInitialMeshOffset(Target, GetBaseRotationOffset().Rotator());
		BodyMesh->SetRelativeLocation(Target + SmoothingDelta);
	}
}

void AMyBondageLifeCharacter::PublishPlacementSnapshot(float DeltaSeconds)
{
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	const bool bFixed = bSitting || !HangingCableFurnitureKey.IsEmpty();
	const bool bStandingStill = Movement && Movement->IsMovingOnGround() && GetVelocity().IsNearlyZero(5.0);
	if (!bFixed && !bStandingStill)
	{
		PlacementSnapshotMode = 0;
		PlacementSnapshotCountdown = 0.0f;
		return;
	}

	PlacementSnapshotCountdown -= DeltaSeconds;
	const uint8 Mode = bFixed ? 2 : 1;
	if (PlacementSnapshotMode == Mode && PlacementSnapshotCountdown > 0.0f)
	{
		return;
	}

	FVector Anchor = GetActorLocation();
	FRotator Rotation = GetActorRotation();
	const FVector FootToCapsule(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	if (bSitting)
	{
		Anchor = SittingLocation + FootToCapsule;
		Rotation = SittingRotation;
	}
	else if (const auto* Furniture = AMyBondageLifeFurnitureBase::FindByKey(GetWorld(), HangingCableFurnitureKey))
	{
		const FTransform Point = Furniture->GetInteractionTransform();
		Anchor = Point.GetLocation() + FootToCapsule;
		Rotation = FRotator(0.0, Point.Rotator().Yaw, 0.0);
	}
	if (bFixed && (!GetActorLocation().Equals(Anchor, 1.0) || !GetActorRotation().Equals(Rotation, 1.0)))
	{
		SetActorLocationAndRotation(Anchor, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	}

	PlacementSnapshotMode = Mode;
	PlacementSnapshotLocation = FRepMovement::RebaseOntoZeroOrigin(Anchor, this);
	++PlacementSnapshotSerial;
	PlacementSnapshotCountdown = 2.0f;
	ForceNetUpdate();
}

void AMyBondageLifeCharacter::OnRep_PlacementSnapshot()
{
	if (GetLocalRole() != ROLE_SimulatedProxy || PlacementSnapshotSerial == LastCheckedPlacementSnapshot)
	{
		return;
	}
	LastCheckedPlacementSnapshot = PlacementSnapshotSerial;
	const bool bFixed = bSitting || !HangingCableFurnitureKey.IsEmpty();
	if (PlacementSnapshotMode == 0 || (PlacementSnapshotMode == 2) != bFixed
		|| (!bFixed && !GetReplicatedMovement().LinearVelocity.IsNearlyZero(5.0)))
	{
		return;
	}

	RefreshMeshPlacement();
	const FVector Anchor = FRepMovement::RebaseOntoLocalOrigin(PlacementSnapshotLocation, this);
	const bool bRootDrift = FMath::Abs(Anchor.Z - GetActorLocation().Z) > 8.0
		|| (PlacementSnapshotMode == 2 && !Anchor.Equals(GetActorLocation(), 8.0));
	const bool bMeshDrift = FMath::Abs(GetMesh()->GetRelativeLocation().Z - GetBaseTranslationOffset().Z) > 10.0;
	if (bRootDrift || bMeshDrift)
	{
		if (bRootDrift)
		{
			FVector CorrectedLocation = GetActorLocation();
			CorrectedLocation.Z = Anchor.Z;
			SetActorLocation(bFixed ? Anchor : CorrectedLocation, false, nullptr, ETeleportType::TeleportPhysics);
		}
		GetCharacterMovement()->ResetPredictionData_Client();
		GetMesh()->SetRelativeLocation(GetBaseTranslationOffset());
		bResetRemoteBreastSprings = true;
	}
}

void AMyBondageLifeCharacter::UpdateRemoteBreastSprings()
{
	if (GetLocalRole() != ROLE_SimulatedProxy)
	{
		return;
	}

	USkeletalMeshComponent* BodyMesh = GetMesh();
	UAnimInstance* Anim = BodyMesh ? BodyMesh->GetAnimInstance() : nullptr;
	const bool bFixed = bSitting || !HangingCableFurnitureKey.IsEmpty();
	if (!Anim)
	{
		ConfiguredBreastSpringInstance.Reset();
		return;
	}
	if (!bResetRemoteBreastSprings && ConfiguredBreastSpringInstance.Get() == Anim && bBreastSpringsFixed == bFixed)
	{
		return;
	}

	const IAnimClassInterface* AnimClass = IAnimClassInterface::GetFromClass(Anim->GetClass());
	if (!AnimClass)
	{
		return;
	}

	BodyMesh->HandleExistingParallelEvaluationTask(true, true);
	ConfiguredBreastSpringInstance = Anim;
	bBreastSpringsFixed = bFixed;
	bResetRemoteBreastSprings = false;
	for (const FStructProperty* Property : AnimClass->GetAnimNodeProperties())
	{
		if (Property->Struct != FAnimNode_SpringBone::StaticStruct())
		{
			continue;
		}

		FAnimNode_SpringBone* Spring = Property->ContainerPtrToValuePtr<FAnimNode_SpringBone>(Anim);
		static const FName LeftBreast(TEXT("breast_l"));
		static const FName RightBreast(TEXT("breast_r"));
		if (Spring->SpringBone.BoneName == LeftBreast || Spring->SpringBone.BoneName == RightBreast)
		{
			// Fixed poses follow the authored loop. Limit spring travel during network corrections in motion.
			const auto* Defaults = Property->ContainerPtrToValuePtr<FAnimNode_SpringBone>(Anim->GetClass()->GetDefaultObject());
			constexpr double MaxRemoteTravel = 0.6;
			Spring->MaxDisplacement = bFixed ? 0.0 : Defaults->bLimitDisplacement
				? FMath::Min(MaxRemoteTravel, Defaults->MaxDisplacement) : MaxRemoteTravel;
			Spring->ErrorResetThresh = FMath::Clamp(Defaults->ErrorResetThresh, 0.5, 3.0);
			Spring->SpringDamping = FMath::Max(Defaults->SpringDamping, 12.0);
			Spring->bLimitDisplacement = true;
			Spring->RemainingTime = 0.f;
			Spring->BoneVelocity = FVector::ZeroVector;
		}
	}
}

void AMyBondageLifeCharacter::SetFurnitureIgnoreHeel(bool bIgnore)
{
	if (bFurnitureIgnoreHeel != bIgnore)
	{
		bFurnitureIgnoreHeel = bIgnore;
		OnRep_FurnitureIgnoreHeel();
	}
}

void AMyBondageLifeCharacter::OnRep_FurnitureIgnoreHeel()
{
	RefreshMeshPlacement();
}

void AMyBondageLifeCharacter::OnRep_Skin()
{
	ApplySkin();
}

void AMyBondageLifeCharacter::ApplySkin()
{
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh)
	{
		return;
	}

	const FMyBondageLifeSkinItem* Skin = FMyBondageLifeSkinCatalog::Find(SkinId);
	UMaterialInterface* BodyMaterial = Skin ? Skin->BodyMaterial.LoadSynchronous() : nullptr;
	UMaterialInterface* YatoeMaterial = Skin ? Skin->YatoeMaterial.LoadSynchronous() : nullptr;

	SkinBodyMaterials.Reset();

	auto ApplyUnderwearMaterial = [this, BodyMesh](FName SlotName, UMaterialInterface* Material)
	{
		const int32 Index = BodyMesh->GetMaterialIndex(SlotName);
		if (Index == INDEX_NONE)
		{
			return;
		}
		// A blank table field clears the previous skin override and uses the mesh material.
		BodyMesh->SetMaterial(Index, Material);
		if (Material)
		{
			SkinBodyMaterials.Add(SlotName, Material);
		}
	};
	ApplyUnderwearMaterial(TEXT("body_bra"), Skin ? Skin->BraMaterial.LoadSynchronous() : nullptr);
	ApplyUnderwearMaterial(TEXT("body_underwear"), Skin ? Skin->UnderwearMaterial.LoadSynchronous() : nullptr);

	static const FName BodySlots[] = { TEXT("upbody"), TEXT("leg"), TEXT("hand"), TEXT("feet") };

	// 身体网格 + 所有挂载网格（头发/衣物/拘束）里同名的材质槽一起换。
	TArray<USkeletalMeshComponent*> Components;
	GetComponents<USkeletalMeshComponent>(Components);

	for (USkeletalMeshComponent* Component : Components)
	{
		if (!Component)
		{
			continue;
		}

		if (BodyMaterial)
		{
			for (const FName& SlotName : BodySlots)
			{
				const int32 Index = Component->GetMaterialIndex(SlotName);
				if (Index == INDEX_NONE)
				{
					continue;
				}

				UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(BodyMaterial, this);
				if (Mid)
				{
					if (Component == BodyMesh)
					{
						SkinBodyMaterials.Add(SlotName, Mid);
					}
					Component->SetMaterial(Index, Mid);
				}
			}
		}

		if (YatoeMaterial)
		{
			const int32 YatoeIndex = Component->GetMaterialIndex(TEXT("yatoe"));
			if (YatoeIndex != INDEX_NONE)
			{
				if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(YatoeMaterial, this))
				{
					if (Component == BodyMesh)
					{
						SkinBodyMaterials.Add(TEXT("yatoe"), Mid);
					}
					Component->SetMaterial(YatoeIndex, Mid);
				}
			}
		}
	}

	const int32 EarIndex = BodyMesh->GetMaterialIndex(EarSkinSlot);
	if (EarIndex != INDEX_NONE && EarFaceMaterial)
	{
		if (UMaterialInstanceDynamic* EarMaterial = UMaterialInstanceDynamic::Create(EarFaceMaterial, this))
		{
			SkinBodyMaterials.Add(EarSkinSlot, EarMaterial);
			BodyMesh->SetMaterial(EarIndex, EarMaterial);
		}
	}

	// 隐藏材质优先级最高：皮肤铺完之后再盖透明材质（只作用于身体）。
	ApplyBodyPartHiding();
	ApplySkinColor();
	ApplyMakeup();
}
void AMyBondageLifeCharacter::ServerSetSkin_Implementation(int32 InSkinId)
{
	SkinId = FMath::Clamp(InSkinId, 1, 64);
	ApplySkin();
}

void AMyBondageLifeCharacter::ApplyBodyPreset(const FMyBondageLifeBodyProfile& Profile)
{
	if (!Profile.IsValid())
	{
		return;
	}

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
	ButtIndex = Profile.ButtIndex;
	IdlePoseType = Profile.IdlePose;
	WalkPoseType = Profile.WalkPose;

	ApplyHeightScale();
	ApplyHairStyle();
	ApplySkin();
	ApplyEye();
	ApplyBodyProportions();
	if (!HasAuthority())
	{
		ServerApplyBodyPreset(Profile);
	}
}

void AMyBondageLifeCharacter::ServerApplyBodyPreset_Implementation(const FMyBondageLifeBodyProfile& Profile)
{
	ApplyBodyPreset(Profile);
}

void AMyBondageLifeCharacter::SetOutfitColors(const TArray<FString>& InColors)
{
	OutfitColorHex = InColors;
	ApplyOutfitColors();
}

void AMyBondageLifeCharacter::ApplyOutfitColors()
{
	for (const TPair<int32, TObjectPtr<USkeletalMeshComponent>>& Pair : OutfitComponents)
	{
		USkeletalMeshComponent* Component = Pair.Value;
		if (!Component)
		{
			continue;
		}

		TArray<FName> ComponentSlotNames = Component->GetMaterialSlotNames();

		for (int32 Channel = 1; Channel <= 3; ++Channel)
		{
			const int32 ColorIndex = Pair.Key * 3 + (Channel - 1);
			if (!OutfitColorHex.IsValidIndex(ColorIndex))
			{
				continue;
			}

			const FString Hex = OutfitColorHex[ColorIndex];
			if (Hex.IsEmpty())
			{
				// 预设/清空染色：把之前创建的动态材质参数恢复到基础材质默认值。
				const FName ParameterName(*FString::Printf(TEXT("Color%d"), Channel));
				TArray<TObjectPtr<UMaterialInterface>>* BaseMaterials = OutfitBaseMaterials.Find(Component);
				for (int32 MaterialIndex = 0; MaterialIndex < Component->GetNumMaterials(); ++MaterialIndex)
				{
					const FName SlotName = ComponentSlotNames.IsValidIndex(MaterialIndex) ? ComponentSlotNames[MaterialIndex] : NAME_None;
					const bool bCoveredSockSlot = SlotName == TEXT("sock1") || SlotName == TEXT("sock2");
					if (Pair.Key == 10 && bCoveredSockSlot)
					{
						continue;
					}

					UMaterialInterface* Material = Component->GetMaterial(MaterialIndex);
					TObjectPtr<UMaterialInterface>* HiddenSockSource = nullptr;
					if (Pair.Key == 9 && bCoveredSockSlot && HiddenBodyMaterial && Material == HiddenBodyMaterial.Get())
					{
						if (BaseMaterials && BaseMaterials->IsValidIndex(MaterialIndex))
						{
							HiddenSockSource = &(*BaseMaterials)[MaterialIndex];
							Material = HiddenSockSource->Get();
						}
					}

					UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Material);
					if (!Mid && HiddenSockSource)
					{
						Mid = Cast<UMaterialInstanceDynamic>(*HiddenSockSource);
					}
					if (!Mid || !BaseMaterials || !BaseMaterials->IsValidIndex(MaterialIndex))
					{
						continue;
					}

					UMaterialInterface* DefaultSource = (*BaseMaterials)[MaterialIndex].Get();
					if (UMaterialInstance* Instance = Cast<UMaterialInstance>(DefaultSource))
					{
						DefaultSource = Instance->Parent;
					}
					FLinearColor DefaultColor;
					if (DefaultSource && DefaultSource->GetVectorParameterValue(FMaterialParameterInfo(ParameterName), DefaultColor))
					{
						Mid->SetVectorParameterValue(ParameterName, DefaultColor);
					}
				}
				continue;
			}

			const FColor Parsed = FColor::FromHex(Hex);
			const FLinearColor Color = FLinearColor::FromSRGBColor(Parsed);
			const FName ParameterName(*FString::Printf(TEXT("Color%d"), Channel));

			for (int32 MaterialIndex = 0; MaterialIndex < Component->GetNumMaterials(); ++MaterialIndex)
			{
				const FName SlotName = ComponentSlotNames.IsValidIndex(MaterialIndex) ? ComponentSlotNames[MaterialIndex] : NAME_None;
				const bool bCoveredSockSlot = SlotName == TEXT("sock1") || SlotName == TEXT("sock2");
				if (Pair.Key == 10 && bCoveredSockSlot)
				{
					continue;
				}

				UMaterialInterface* Material = Component->GetMaterial(MaterialIndex);
				TObjectPtr<UMaterialInterface>* HiddenSockSource = nullptr;
				if (Pair.Key == 9 && bCoveredSockSlot && HiddenBodyMaterial && Material == HiddenBodyMaterial.Get())
				{
					if (auto* BaseMaterials = OutfitBaseMaterials.Find(Component); BaseMaterials && BaseMaterials->IsValidIndex(MaterialIndex))
					{
						HiddenSockSource = &(*BaseMaterials)[MaterialIndex];
						Material = HiddenSockSource->Get();
					}
				}

				// Only tint materials that actually expose ColorN.
				if (!Material) { continue; }
				FLinearColor DummyColor;
				if (!Material->GetVectorParameterValue(FMaterialParameterInfo(ParameterName), DummyColor))
				{
					continue;
				}

				UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Material);
				if (!Mid)
				{
					Mid = UMaterialInstanceDynamic::Create(Material, this);
					if (!Mid)
					{
						continue;
					}
					if (HiddenSockSource)
					{
						*HiddenSockSource = Mid;
					}
					else
					{
						Component->SetMaterial(MaterialIndex, Mid);
					}
				}
				Mid->SetVectorParameterValue(ParameterName, Color);
			}
		}
	}
	USkeletalMeshComponent* Shoes = OutfitComponents.FindRef(10);
	USkeletalMeshComponent* Socks = OutfitComponents.FindRef(9);
	const USkeletalMesh* ShoeAsset = Shoes ? Shoes->GetSkeletalMeshAsset() : nullptr;
	if (!ShoeAsset)
	{
		return;
	}

	const auto* SockMaterials = Socks ? OutfitBaseMaterials.Find(Socks) : nullptr;
	static const FName CoveredSockSlots[] = { TEXT("sock1"), TEXT("sock2") };
	for (const FName Slot : CoveredSockSlots)
	{
		const int32 ShoeIndex = Shoes->GetMaterialIndex(Slot);
		const int32 SockIndex = Socks ? Socks->GetMaterialIndex(Slot) : INDEX_NONE;
		if (!ShoeAsset->GetMaterials().IsValidIndex(ShoeIndex)
			|| (HiddenBodyMaterial && Shoes->GetMaterial(ShoeIndex) == HiddenBodyMaterial.Get()))
		{
			continue;
		}

		UMaterialInterface* Material = ShoeAsset->GetMaterials()[ShoeIndex].MaterialInterface;
		if (HiddenBodyMaterial && SockMaterials && SockMaterials->IsValidIndex(SockIndex)
			&& Socks->GetMaterial(SockIndex) == HiddenBodyMaterial.Get()
			&& (*SockMaterials)[SockIndex] && (*SockMaterials)[SockIndex] != HiddenBodyMaterial)
		{
			Material = (*SockMaterials)[SockIndex].Get();
		}
		if (Shoes->GetMaterial(ShoeIndex) != Material)
		{
			Shoes->SetMaterial(ShoeIndex, Material);
		}
	}

}

void AMyBondageLifeCharacter::SetOutfitColorChannel(int32 SlotIndex, int32 Channel, const FString& HexColor)
{
	const int32 Index = SlotIndex * 3 + (Channel - 1);
	if (Index < 0)
	{
		return;
	}

	while (OutfitColorHex.Num() <= Index)
	{
		OutfitColorHex.Add(FString());
	}

	OutfitColorHex[Index] = HexColor;
	ApplyOutfitColors();
}
// ---------------------------------------------------------------------------
// Sitting
// ---------------------------------------------------------------------------

void AMyBondageLifeCharacter::ServerSitOnSeat_Implementation(AMyBondageLifeSeatBase* Seat)
{
	if (bSitting || !IsValid(Seat) || Seat->GetWorld() != GetWorld())
	{
		return;
	}

	// Only the room authority chooses and claims a point. The next request in the
	// same tick sees this claim, even when clients still see the point as available.
	double MaxDistanceSquared = AMyBondageLifeSeatBase::InteractionDistanceSquared;
	const USceneComponent* Point = Seat->FindClosestAvailableSitPoint(*this, MaxDistanceSquared);
	if (!Point)
	{
		return;
	}

	OccupiedSeat = Seat;
	OccupiedSeatPoint = Point->GetFName();
	SittingLocation = Point->GetComponentLocation();
	SittingRotation = Point->GetComponentRotation();
	SittingOffset = static_cast<float>(Seat->GetSitOffset());
	bSitting = true;
	ApplySitting();
	ForceNetUpdate();
}

void AMyBondageLifeCharacter::ServerStandUp_Implementation()
{
	if (!bSitting)
	{
		return;
	}

	const AMyBondageLifeSeatBase* Seat = Cast<AMyBondageLifeSeatBase>(OccupiedSeat.Get());
	const USceneComponent* ExitPoint = IsValid(Seat) ? Seat->FindExitPoint() : nullptr;
	bSitting = false;
	OccupiedSeat = nullptr;
	OccupiedSeatPoint = NAME_None;
	SittingOffset = 0.0f;
	ApplySitting();
	if (ExitPoint)
	{
		const FVector Location = ExitPoint->GetComponentLocation()
			+ FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
		if (!IsLocallyControlled()) { ClientMoveToSeatExit(Location); }
	}
	ForceNetUpdate();
}

void AMyBondageLifeCharacter::ClientMoveToSeatExit_Implementation(FVector Location)
{
	SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
}

void AMyBondageLifeCharacter::OnRep_Sitting()
{
	ApplySitting();
}

void AMyBondageLifeCharacter::OnRep_ReplicatedMovement()
{
	Super::OnRep_ReplicatedMovement();
	KeepSeatFacing();
}

void AMyBondageLifeCharacter::KeepSeatFacing()
{
	if (bSitting && !GetActorRotation().Equals(SittingRotation, 0.1))
	{
		SetActorRotation(SittingRotation, ETeleportType::TeleportPhysics);
	}
}

void AMyBondageLifeCharacter::ApplySitting()
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (AnimInstance)
	{
		// AnimBP 里的 BOOL 变量 InSit
		if (FBoolProperty* Property = CastField<FBoolProperty>(
			AnimInstance->GetClass()->FindPropertyByName(TEXT("InSit"))))
		{
			Property->SetPropertyValue_InContainer(AnimInstance, bSitting);
		}
	}

	RefreshMeshPlacement();
	ApplyPetCameraOffset();

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		if (bSitting && !SeatPreviousSmoothingMode.IsSet())
		{
			// Discard the last walking rotation still being interpolated onto the seated mesh.
			SeatPreviousSmoothingMode = Movement->NetworkSmoothingMode;
			Movement->NetworkSmoothingMode = ENetworkSmoothingMode::Disabled;
			Movement->bNetworkSmoothingComplete = true;
			if (USkeletalMeshComponent* BodyMesh = GetMesh())
			{
				BodyMesh->SetRelativeLocationAndRotation(GetBaseTranslationOffset(), GetBaseRotationOffset());
			}
		}
		else if (!bSitting && SeatPreviousSmoothingMode.IsSet())
		{
			Movement->NetworkSmoothingMode = SeatPreviousSmoothingMode.GetValue();
			SeatPreviousSmoothingMode.Reset();
		}
		if (GetLocalRole() != ROLE_SimulatedProxy)
		{
			if (bSitting)
			{
				Movement->StopMovementImmediately();
				Movement->DisableMovement();
			}
			else if (HangingCableFurnitureKey.IsEmpty())
			{
				Movement->SetMovementMode(MOVE_Walking);
			}
		}
	}

	if (bSitting && GetLocalRole() != ROLE_SimulatedProxy)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		SetActorLocationAndRotation(SittingLocation + FVector(0.0f, 0.0f, CapsuleHalfHeight),
			SittingRotation, false, nullptr, ETeleportType::TeleportPhysics);
	}
	KeepSeatFacing();

	if (IsLocallyControlled())
	{
		if (USpringArmComponent* Boom = GetCameraBoom())
		{
			Boom->bDoCollisionTest = true;
			Boom->TargetOffset = FVector(0.0f, 0.0f, bSitting && !bInPetMode ? SittingOffset : 0.0f);
			if (bSitting)
			{
				Boom->TargetArmLength = 220.0f;
			}
		}
	}
}

void AMyBondageLifeCharacter::SetRestraintColorChannel(int32 Slot, int32 Channel, const FString& HexColor)
{
	RestraintColorHex.FindOrAdd(Slot).Add(Channel, HexColor);
	ApplyRestraintColors();
}

void AMyBondageLifeCharacter::ApplyRestraintColors()
{
	// 只对"当前槽位自己"的组件应用该槽位的颜色，避免一个槽改色影响到其它槽。
	for (const TPair<int32, TObjectPtr<USkeletalMeshComponent>>& Entry : RestraintComponentsBySlot)
	{
		USkeletalMeshComponent* Component = Entry.Value;
		if (!Component)
		{
			continue;
		}

		const TMap<int32, FString>* ChannelColors = RestraintColorHex.Find(Entry.Key);
		if (!ChannelColors)
		{
			continue;
		}

		for (const TPair<int32, FString>& ChannelPair : *ChannelColors)
		{
			const FString& Hex = ChannelPair.Value;
			if (Hex.Len() != 7)
			{
				continue;
			}

			const FLinearColor Color = FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
			const FName ParameterName(*FString::Printf(TEXT("Color%d"), ChannelPair.Key));

			for (int32 MaterialIndex = 0; MaterialIndex < Component->GetNumMaterials(); ++MaterialIndex)
			{
				UMaterialInterface* Material = Component->GetMaterial(MaterialIndex);
				if (!Material)
				{
					continue;
				}

				FLinearColor Dummy;
				if (!Material->GetVectorParameterValue(FMaterialParameterInfo(ParameterName), Dummy))
				{
					continue;
				}

				UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Material);
				if (!Mid)
				{
					Mid = UMaterialInstanceDynamic::Create(Material, this);
					if (!Mid)
					{
						continue;
					}
					Component->SetMaterial(MaterialIndex, Mid);
				}
				Mid->SetVectorParameterValue(ParameterName, Color);
			}
		}
	}
}
void AMyBondageLifeCharacter::SetRestraintColors(const TArray<FString>& Colors)
{
	RestraintColorArray = Colors;
	RestraintColorHex.Reset();

	for (int32 Index = 0; Index < Colors.Num(); ++Index)
	{
		if (Colors[Index].IsEmpty())
		{
			continue;
		}
		const int32 SlotIndex = Index / 3;
		const int32 Channel = (Index % 3) + 1;
		RestraintColorHex.FindOrAdd(SlotIndex).Add(Channel, Colors[Index]);
	}

	ApplyRestraintColors();
}

void AMyBondageLifeCharacter::OnRep_RestraintColors()
{
	SetRestraintColors(RestraintColorArray);
}

void AMyBondageLifeCharacter::SetEmoteAnimFlag(bool bActive)
{
	bEmoteAnimFlag = bActive;
	EmoteAnimFlagRetries = 0;
	ApplyEmoteAnimFlag();
}

void AMyBondageLifeCharacter::ApplyEmoteAnimFlag()
{
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Anim)
	{
		if (FBoolProperty* FlagProperty = CastField<FBoolProperty>(
			Anim->GetClass()->FindPropertyByName(TEXT("EmoteAnmi"))))
		{
			FlagProperty->SetPropertyValue_InContainer(Anim, bEmoteAnimFlag);
			return;
		}
	}

	// AnimBP / 变量可能晚一点才就绪，短时间重试几次。
	if (EmoteAnimFlagRetries < 20 && GetWorld())
	{
		++EmoteAnimFlagRetries;
		FTimerHandle RetryHandle;
		GetWorld()->GetTimerManager().SetTimer(RetryHandle,
			FTimerDelegate::CreateWeakLambda(this, [this]() { ApplyEmoteAnimFlag(); }), 0.1f, false);
	}
}void AMyBondageLifeCharacter::PlayEmote(UAnimMontage* Montage, bool bIgnoreHeel, const FString& SoundPath)
{
	if (!Montage)
	{
		return;
	}

	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!AnimInstance)
	{
		return;
	}

	// 同一时间只播放一个表情：先停掉当前。
	if (CurrentEmote && AnimInstance->Montage_IsPlaying(CurrentEmote))
	{
		AnimInstance->Montage_Stop(0.15f, CurrentEmote);
	}

	AnimInstance->Montage_Play(Montage, 1.0f, EMontagePlayReturnType::MontageLength, 0.0f, false);
	CurrentEmote = Montage;
	bEmoteIgnoreHeel = bIgnoreHeel;
	RefreshMeshPlacement();
	SetEmoteAnimFlag(true);
	StartEmoteSound(SoundPath);
}

void AMyBondageLifeCharacter::StopEmote()
{
	SetEmoteAnimFlag(false);
	StopEmoteSound();

	if (!CurrentEmote)
	{
		return;
	}

	if (UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		if (AnimInstance->Montage_IsPlaying(CurrentEmote))
		{
			AnimInstance->Montage_Stop(0.2f, CurrentEmote);
		}
	}
	CurrentEmote = nullptr;
	if (bEmoteIgnoreHeel)
	{
		bEmoteIgnoreHeel = false;
		RefreshMeshPlacement();
	}
}
void AMyBondageLifeCharacter::ServerPlayEmote_Implementation(const FString& MontagePath, bool bIgnoreHeel, const FString& SoundPath)
{
	MulticastPlayEmote(MontagePath, bIgnoreHeel, SoundPath);
}

void AMyBondageLifeCharacter::MulticastPlayEmote_Implementation(const FString& MontagePath, bool bIgnoreHeel, const FString& SoundPath)
{
	if (MontagePath.IsEmpty())
	{
		return;
	}

	if (UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, *MontagePath))
	{
		PlayEmote(Montage, bIgnoreHeel, SoundPath);
	}
}
void AMyBondageLifeCharacter::SetRoomActionAnimation(bool bKneel, bool bActive)
{
	const uint8 Mask = bKneel ? 1 : 2;
	const uint8 Flags = bActive ? RoomActionAnimationFlags | Mask : RoomActionAnimationFlags & ~Mask;
	if (Flags == RoomActionAnimationFlags)
	{
		return;
	}
	RoomActionAnimationFlags = Flags;
	OnRep_RoomActionAnimation();
	if (HasAuthority())
	{
		ForceNetUpdate();
	}
	else
	{
		ServerSetRoomActionAnimation(bKneel, bActive);
	}
}

void AMyBondageLifeCharacter::ServerSetRoomActionAnimation_Implementation(bool bKneel, bool bActive)
{
	SetRoomActionAnimation(bKneel, bActive);
}

void AMyBondageLifeCharacter::OnRep_RoomActionAnimation()
{
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim)
	{
		return;
	}

	const bool bKneel = (RoomActionAnimationFlags & 1) != 0;
	const bool bStruggle = (RoomActionAnimationFlags & 2) != 0;
	const FName Row(bKneel ? TEXT("2") : IsPetModeActive() ? TEXT("5")
		: !GetRestraintItemIdForSlot(3).IsNone() ? TEXT("3") : TEXT("4"));
	const auto* Item = (bKneel || bStruggle) ? FMyBondageLifeEmoteCatalog::Find(Row) : nullptr;
	UAnimMontage* Montage = Item ? Item->Montage.LoadSynchronous() : nullptr;
	if (Montage == RoomActionMontage && (!Montage || Anim->Montage_IsPlaying(Montage)))
	{
		return;
	}
	if (RoomActionMontage && CurrentEmote == RoomActionMontage)
	{
		StopEmote();
	}
	RoomActionMontage = Montage;
	if (Montage)
	{
		PlayEmote(Montage, Item->bIgnoreHeel, Item->PlaySound.ToSoftObjectPath().ToString());
		if (bKneel && Montage->CompositeSections.Num() > 0)
		{
			const FName LastSection = Montage->CompositeSections.Last().SectionName;
			Anim->Montage_SetNextSection(LastSection, LastSection, Montage);
		}
	}
}

void AMyBondageLifeCharacter::ServerAnnounceSystemMessage_Implementation(const FString& Text)
{
	if (Text.IsEmpty() || Text.Len() > 256)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (auto* PC = Cast<AMyBondageLifePlayerController>(It->Get()))
		{
			PC->ClientReceiveRoomSystemMessage(Text);
		}
	}
}

void AMyBondageLifeCharacter::MulticastSystemMessage_Implementation(const FString& Text)
{
	if (AMyBondageLifePlayerController* ChatController = Cast<AMyBondageLifePlayerController>(GetController()))
	{
		ChatController->ShowSystemChatMessage(Text);
	}
	else if (AMyBondageLifePlayerController* LocalController = Cast<AMyBondageLifePlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		LocalController->ShowSystemChatMessage(Text);
	}
}
void AMyBondageLifeCharacter::SetLibidoScreenLevel(int32 InLevel)
{
	LibidoScreenLevel = FMath::Clamp(InLevel, 0, 2);
}

void AMyBondageLifeCharacter::SetLibidoGasping(bool bEnabled)
{
	if (bLibidoGasping == bEnabled)
	{
		return;
	}
	bLibidoGasping = bEnabled;
	if (HasAuthority())
	{
		if (bEnabled)
		{
			ScheduleLibidoGasp();
		}
		else
		{
			GetWorldTimerManager().ClearTimer(LibidoGaspingTimer);
			MulticastLibidoGasp(false);
		}
	}
	else
	{
		ServerSetLibidoGasping(bEnabled);
	}
}

void AMyBondageLifeCharacter::ServerSetLibidoGasping_Implementation(bool bEnabled)
{
	SetLibidoGasping(bEnabled);
}

void AMyBondageLifeCharacter::ScheduleLibidoGasp()
{
	GetWorldTimerManager().SetTimer(LibidoGaspingTimer, this,
		&AMyBondageLifeCharacter::PlayLibidoGasp, FMath::FRandRange(9.0f, 12.0f), false);
}

void AMyBondageLifeCharacter::PlayLibidoGasp()
{
	if (!bLibidoGasping)
	{
		return;
	}
	MulticastLibidoGasp(true);
	ScheduleLibidoGasp();
}

void AMyBondageLifeCharacter::MulticastLibidoGasp_Implementation(bool bPlay)
{
	if (!LibidoGaspingAudio || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (bPlay)
	{
		if (LibidoGaspingAudio->Sound && !LibidoGaspingAudio->IsPlaying())
		{
			LibidoGaspingAudio->Play();
		}
	}
	else
	{
		LibidoGaspingAudio->Stop();
	}
}

void AMyBondageLifeCharacter::BeginClimax()
{
	if (bClimaxActive)
	{
		return;
	}
	bClimaxActive = true;

	// 动画由服务器广播，所有客户端（含自己）都会设置 OnSex。
	ServerSetClimax(true);

	// 镜头临时拉近
	if (USpringArmComponent* Boom = GetCameraBoom())
	{
		if (ClimaxSavedArmLength < 0.0f)
		{
			ClimaxSavedArmLength = Boom->TargetArmLength;
		}

		// 无论当前镜头多远，都固定到一个较近的距离。
		const float BaseArm = DefaultArmLength > 0.0f ? DefaultArmLength : 300.0f;
		ClimaxLockedArmLength = FMath::Clamp(BaseArm * 0.45f, 120.0f, 220.0f);
		Boom->TargetArmLength = ClimaxLockedArmLength;
	}

	// 音效由 MulticastSetClimax 在所有客户端播放（见下）。
}

void AMyBondageLifeCharacter::EndClimax()
{
	if (!bClimaxActive)
	{
		return;
	}
	bClimaxActive = false;

	ServerSetClimax(false);

	if (USpringArmComponent* Boom = GetCameraBoom())
	{
		if (ClimaxSavedArmLength >= 0.0f)
		{
			Boom->TargetArmLength = ClimaxSavedArmLength;
			ClimaxSavedArmLength = -1.0f;
			ClimaxLockedArmLength = -1.0f;
		}
	}
}

void AMyBondageLifeCharacter::ApplyClimaxAnim(bool bActive)
{
	if (const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		if (FBoolProperty* SexProperty = FindFProperty<FBoolProperty>(AnimInstance->GetClass(), TEXT("OnSex")))
		{
			SexProperty->SetPropertyValue_InContainer(const_cast<UAnimInstance*>(AnimInstance), bActive);
		}
	}
}

void AMyBondageLifeCharacter::ServerSetClimax_Implementation(bool bActive)
{
	// 服务器把状态广播给所有客户端（包括发起者），让所有人都播放高潮动画。
	MulticastSetClimax(bActive);
}

void AMyBondageLifeCharacter::MulticastSetClimax_Implementation(bool bActive)
{
	ApplyClimaxAnim(bActive);

	if (bActive)
	{
		// 3D 播放：房间内所有客户端都能听到。
		if (USoundBase* ClimaxSound = LoadObject<USoundBase>(nullptr,
			TEXT("/Game/Characters/Sound/Sex/Sound_Climax_Cue.Sound_Climax_Cue")))
		{
			UGameplayStatics::PlaySoundAtLocation(this, ClimaxSound, GetActorLocation());
		}
	}
}

// ---------------------------------------------------------------------------
// 拘束穿戴流程
// ---------------------------------------------------------------------------

void AMyBondageLifeCharacter::PlayBondageMontage()
{
	// 手臂被拘束时不播放捆绑动画（无法做动作），音效照常。
	if (IsArmsRestrained())
	{
		UE_LOG(LogMyBondageLife, Log, TEXT("Bondage: montage skipped (arms restrained)."));
	}
	else
	{
		// 腿部拘束：Leg_Free(0) 用原动画；Leg_Together(1)/Leg_Pet(2) 用 legbondage 动画。
		const bool bLegBound = LegBoundType != 0;
		static const TCHAR* FreeMontagePath = TEXT("/Game/Characters/MainCharc/FinalYab/Animation/IKAnmi_bondage_Montage.IKAnmi_bondage_Montage");
		static const TCHAR* LegMontagePath = TEXT("/Game/Characters/MainCharc/FinalYab/Animation/IKAnmi_bondage_legbondage_Montage.IKAnmi_bondage_legbondage_Montage");
		const TCHAR* MontagePath = bLegBound ? LegMontagePath : FreeMontagePath;
			TEXT("/Game/Characters/MainCharc/FinalYab/Animation/IKAnmi_bondage_Montage.IKAnmi_bondage_Montage");

		if (UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, MontagePath))
		{
			ActiveBondageMontage = Montage;
			PlayAnimMontage(Montage);
		}
	}

	if (USoundBase* Cue = LoadObject<USoundBase>(nullptr,
		TEXT("/Game/Characters/Sound/UI/Bondage_Cue.Bondage_Cue")))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Cue, GetActorLocation());
	}
}

void AMyBondageLifeCharacter::ServerStartBondage_Implementation(AMyBondageLifeCharacter* Target, float Duration, bool bSelfTarget, int32 SlotIndex, FName ItemId, const FString& InTargetAccount)
{
	if (!Target || bBondageInProgress)
	{
		return;
	}

	// 任何一方在坐着都先站起来。
	auto ForceStand = [](AMyBondageLifeCharacter* Who)
	{
		if (!Who || !Who->IsSitting())
		{
			return;
		}

		Who->ServerStandUp();
	};

	ForceStand(this);
	ForceStand(Target);

	// 拘束者移动到被缚者身后。
	if (!bSelfTarget)
	{
		// 从近到远尝试站位：60 → 45 → 30，带 sweep 避免穿墙。
		const FVector TargetLocation = Target->GetActorLocation();
		const FVector BackDir = -Target->GetActorForwardVector();
		static const float Distances[] = { 60.0f, 45.0f, 30.0f };

		FVector ChosenLocation = GetActorLocation();
		bool bPlaced = false;
		for (const float Distance : Distances)
		{
			const FVector Candidate = TargetLocation + BackDir * Distance;
			FHitResult Hit;
			SetActorLocation(Candidate, true, &Hit, ETeleportType::None);
			if (!Hit.bBlockingHit)
			{
				ChosenLocation = Candidate;
				bPlaced = true;
				break;
			}
		}

		if (!bPlaced)
		{
			// 身后完全被挡住：留在原地，只转身面向对方。
			ChosenLocation = GetActorLocation();
		}

		// 面向被缚者。
		const FRotator FacingRotation = (TargetLocation - ChosenLocation).Rotation();
		SetActorRotation(FRotator(0.0f, FacingRotation.Yaw, 0.0f));
	}

	bBondageInProgress = true;
	BondageBinder = this;
	BondageTarget = Target;
	BondageSlot = SlotIndex;
	BondageItem = ItemId;
	Target->bBondageInProgress = true;
	Target->BondageBinder = this;

	AMyBondageLifePlayerController* BinderPC = Cast<AMyBondageLifePlayerController>(GetController());
	AMyBondageLifePlayerController* TargetPC = Cast<AMyBondageLifePlayerController>(Target->GetController());
	// 服务器上的 AccountSubsystem 只代表主机玩家，不能用它取别人的账号；PlayerState 名字在登录时被 SetName 为账号。
	// 聊天文本用角色名（不是账号）。
	FString BinderName = GetCharacterName().ToString();
	if (BinderName.IsEmpty())
	{
		BinderName = GetAccountName();
	}
	if (BinderName.IsEmpty())
	{
		BinderName = GetName();
	}
	FString TargetName = Target->GetCharacterName().ToString();
	if (TargetName.IsEmpty())
	{
		TargetName = InTargetAccount.IsEmpty() ? Target->GetAccountName() : InTargetAccount;
	}
	if (TargetName.IsEmpty())
	{
		TargetName = Target->GetName();
	}

	// 落地穿戴必须用账号，不能用角色名。
	FString ResolvedTargetAccount = InTargetAccount;
	if (ResolvedTargetAccount.IsEmpty())
	{
		ResolvedTargetAccount = Target->GetAccountName();
	}
	if (ResolvedTargetAccount.IsEmpty())
	{
		ResolvedTargetAccount = TargetName;
	}

	BondageBinderDisplayName = BinderName;
	BondageTargetDisplayName = TargetName;
	Target->BondageBinderDisplayName = BinderName;
	Target->BondageTargetDisplayName = TargetName;

	MulticastBondageStart(this, Target, Duration, SlotIndex, ItemId, bSelfTarget, BinderName, TargetName, ResolvedTargetAccount);

	GetWorldTimerManager().SetTimer(BondageTimer, [this, BinderName, TargetName, ResolvedTargetAccount]()
	{
		if (bBondageInProgress)
		{
			bBondageInProgress = false;
			if (AMyBondageLifeCharacter* TargetChar = BondageTarget.Get())
			{
				TargetChar->bBondageInProgress = false;
			}
			MulticastBondageEnd(true, false, BinderName, TargetName, ResolvedTargetAccount);
		}
	}, FMath::Max(0.1f, Duration), false);
}

void AMyBondageLifeCharacter::MulticastBondageStart_Implementation(AMyBondageLifeCharacter* Binder, AMyBondageLifeCharacter* Target, float Duration, int32 SlotIndex, FName ItemId, bool bSelfTarget, const FString& BinderName, const FString& TargetName, const FString& TargetAccount)
{
	// 每个客户端都在拘束者角色上本地播放，确保所有玩家都能看到动画。
	if (Binder)
	{
		Binder->PlayBondageMontage();
	}

	// 用本机玩家控制器：Multicast 会在每个客户端执行，GetController() 拿到的是远端控制器。
	AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	APawn* LocalPawn = PC ? PC->GetPawn() : nullptr;


	{
		if (USoundBase* Cue = LoadObject<USoundBase>(nullptr, TEXT("/Game/Characters/Sound/UI/Bondage_Cue.Bondage_Cue")))
		{
			UGameplayStatics::PlaySoundAtLocation(this, Cue, GetActorLocation());
		}
	}

	if (LocalPawn == Binder) { UE_LOG(LogMyBondageLife, Log, TEXT("Bondage: montage played on server (replicated)")); }

	if (!PC || !LocalPawn)
	{
		return;
	}

	const bool bIsBinder = (LocalPawn == Binder);
	const bool bIsTarget = (LocalPawn == Target);
	if (!bIsBinder && !bIsTarget)
	{
		return;
	}

	const int32 BondageRole = bSelfTarget ? 2 : (bIsBinder ? 0 : 1);
	PC->ClientBondageStarted(Duration, BondageRole, SlotIndex, ItemId, BinderName, TargetName, TargetAccount);
}

void AMyBondageLifeCharacter::MulticastBondageEnd_Implementation(bool bSuccess, bool bResisted, const FString& BinderName, const FString& TargetName, const FString& TargetAccount)
{
	// 过程结束/取消：停止捆绑动画（this 就是拘束者，各客户端本地停）。
	StopAnimMontage(ActiveBondageMontage);
	ActiveBondageMontage = nullptr;
	if (AMyBondageLifePlayerController* PC = Cast<AMyBondageLifePlayerController>(UGameplayStatics::GetPlayerController(this, 0)))
	{
		PC->ClientBondageEnded(bSuccess, bResisted, BinderName, TargetName, TargetAccount);
	}
}

void AMyBondageLifeCharacter::ServerCancelBondage_Implementation()
{
	if (!bBondageInProgress)
	{
		return;
	}

	// 双方在服务器上都存了名字，取消时直接用（谁按都一样）。
	FString BinderName = BondageBinderDisplayName;
	FString TargetName = BondageTargetDisplayName;
	AMyBondageLifeCharacter* TargetChar = BondageTarget.Get();

	if (BinderName.IsEmpty() || TargetName.IsEmpty())
	{
		// 兜底：从双方角色补一次。
		AMyBondageLifeCharacter* BinderChar = BondageBinder ? BondageBinder : this;
		FString FallbackBinder = BinderChar ? BinderChar->GetCharacterName().ToString() : FString();
		FString FallbackTarget = TargetChar ? TargetChar->GetCharacterName().ToString() : FString();
		if (BinderName.IsEmpty()) { BinderName = FallbackBinder; }
		if (TargetName.IsEmpty()) { TargetName = FallbackTarget; }
	}

	const bool bResisted = (BondageBinder != this);
	bBondageInProgress = false;
	if (TargetChar)
	{
		TargetChar->bBondageInProgress = false;
	}

	GetWorldTimerManager().ClearTimer(BondageTimer);
	if (ActiveBondageMontage)
	{
		StopAnimMontage(ActiveBondageMontage);
		ActiveBondageMontage = nullptr;
	}

	MulticastBondageEnd(false, bResisted, BinderName, TargetName, TargetName);
}

FString AMyBondageLifeCharacter::GetAccountName() const
{
	if (!AccountName.IsEmpty())
	{
		return AccountName;
	}

	// 兜底：登录时 PC 会 SetName(账号)，PlayerState 名字在所有客户端一致。
	if (const APlayerState* State = GetPlayerState())
	{
		return State->GetPlayerName();
	}
	return FString();
}

void AMyBondageLifeCharacter::MulticastPlayFurnitureMontage_Implementation(UAnimMontage* Montage)
{
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!Montage || !Anim)
	{
		return;
	}

	if (Anim->Montage_IsPlaying(Montage) || PlayAnimMontage(Montage) > 0.0f)
	{
		ActiveFurnitureMontage = Montage;
	}
}

void AMyBondageLifeCharacter::MulticastStopFurnitureMontage_Implementation()
{
	if (ActiveFurnitureMontage)
	{
		StopAnimMontage(ActiveFurnitureMontage);
		ActiveFurnitureMontage = nullptr;
	}
}

void AMyBondageLifeCharacter::ServerPlayFurnitureMontage_Implementation(UAnimMontage* Montage)
{
	if (!UsesDedicatedFurnitureState()) { MulticastPlayFurnitureMontage(Montage); }
}

void AMyBondageLifeCharacter::ServerStopFurnitureMontage_Implementation()
{
	if (!UsesDedicatedFurnitureState()) { MulticastStopFurnitureMontage(); }
}

void AMyBondageLifeCharacter::ApplyFullAnmi(bool bEnabled)
{
	if (!GetMesh())
	{
		return;
	}
	if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
	{
		if (FBoolProperty* Property = FindFProperty<FBoolProperty>(AnimInstance->GetClass(), TEXT("FullAnmi")))
		{
			Property->SetPropertyValue_InContainer(AnimInstance, bEnabled);
			return;
		}
	}

	UE_LOG(LogMyBondageLife, Warning, TEXT("Furniture: anim variable FullAnmi not found on %s"), *GetName());
}

void AMyBondageLifeCharacter::ServerSetFullAnmi_Implementation(bool bEnabled)
{
	if (!UsesDedicatedFurnitureState()) { MulticastSetFullAnmi(bEnabled); }
}

void AMyBondageLifeCharacter::MulticastSetFullAnmi_Implementation(bool bEnabled)
{
	ApplyFullAnmi(bEnabled);
}

void AMyBondageLifeCharacter::ServerTeleportToFurniture_Implementation(const FString& FurnitureKey)
{
	if (!UsesDedicatedFurnitureState()) { MoveToFurniture(FurnitureKey); }
}

bool AMyBondageLifeCharacter::UsesDedicatedFurnitureState() const
{
	const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AMyBondageLifeGameMode>() : nullptr;
	return Mode && Mode->IsManagedDedicatedRoom();
}

void AMyBondageLifeCharacter::ApplyDedicatedFurnitureState(const FString& FurnitureKey)
{
	if (!HasAuthority() || FurnitureKey == HangingCableFurnitureKey) { return; }

	if (!HangingCableFurnitureKey.IsEmpty())
	{
		MoveOutOfFurniture(true);
		SetFurnitureIgnoredRestraintSlots({});
		MulticastSetFullAnmi(false);
		MulticastStopFurnitureMontage();
	}
	if (const auto* Furniture = AMyBondageLifeFurnitureBase::FindByKey(GetWorld(), FurnitureKey))
	{
		MoveToFurniture(FurnitureKey);
		SetFurnitureIgnoredRestraintSlots(Furniture->GetIgnoredRestraintSlots());
		MulticastSetFullAnmi(true);
		if (auto* Montage = Furniture->GetInteractionMontage()) { MulticastPlayFurnitureMontage(Montage); }
	}
}

void AMyBondageLifeCharacter::MoveToFurniture(const FString& FurnitureKey)
{
	auto* Furniture = AMyBondageLifeFurnitureBase::FindByKey(GetWorld(), FurnitureKey);
	if (!Furniture)
	{
		return;
	}

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetFurnitureIgnoreHeel(Furniture->GetIgnoreHeelOffset());

	Furniture->AdaptToOccupant(this);
	const FTransform Point = Furniture->GetInteractionTransform();
	const FRotator Rotation(0.0, Point.Rotator().Yaw, 0.0);
	SetActorLocationAndRotation(Point.GetLocation() + FVector(0.0, 0.0, Capsule->GetScaledCapsuleHalfHeight()),
		Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	if (HangingCableFurnitureKey != FurnitureKey)
	{
		HangingCableFurnitureKey = FurnitureKey;
		OnRep_HangingCableFurnitureKey();
	}
	ForceNetUpdate();
}

void AMyBondageLifeCharacter::ServerLeaveFurniture_Implementation(bool bMoveForwardIfNoExitPoint)
{
	if (!UsesDedicatedFurnitureState()) { MoveOutOfFurniture(bMoveForwardIfNoExitPoint); }
}

void AMyBondageLifeCharacter::MoveOutOfFurniture(bool bMoveForwardIfNoExitPoint)
{
	if (HangingCableFurnitureKey.IsEmpty())
	{
		return;
	}

	const auto* Furniture = AMyBondageLifeFurnitureBase::FindByKey(GetWorld(), HangingCableFurnitureKey);
	const USceneComponent* ExitPoint = Furniture ? Furniture->FindExitPoint() : nullptr;
	FVector Location = GetActorLocation();
	FRotator Rotation = GetActorRotation();
	if (ExitPoint)
	{
		Location = ExitPoint->GetComponentLocation() + FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		Rotation = FRotator(0.0, ExitPoint->GetComponentRotation().Yaw, 0.0);
	}
	else if (bMoveForwardIfNoExitPoint)
	{
		Location += GetActorForwardVector() * 150.0;
	}

	HangingCableFurnitureKey.Reset();
	OnRep_HangingCableFurnitureKey();
	FinishFurnitureExit(Location, Rotation);
	if (!IsLocallyControlled())
	{
		ClientLeaveFurnitureAt(Location, Rotation);
	}
	ForceNetUpdate();
}

void AMyBondageLifeCharacter::ClientLeaveFurnitureAt_Implementation(FVector Location, FRotator Rotation)
{
	FinishFurnitureExit(Location, Rotation);
}

void AMyBondageLifeCharacter::FinishFurnitureExit(const FVector& Location, const FRotator& Rotation)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->StopMovementImmediately();
	SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	GetCapsuleComponent()->SetCollisionProfileName(TEXT("Pawn"));
	GetMesh()->SetCollisionProfileName(TEXT("CharacterMesh"));
	SetFurnitureIgnoreHeel(false);
	Movement->SetMovementMode(MOVE_Walking);
	if (IsLocallyControlled() && GetController())
	{
		GetController()->SetControlRotation(Rotation);
	}
}

void AMyBondageLifeCharacter::ServerSetTractionLeaderAccount_Implementation(const FString& LeaderAccount)
{
	if (LeaderAccount.Len() <= 64 && (LeaderAccount.IsEmpty() || !LeaderAccount.Equals(GetAccountName(), ESearchCase::IgnoreCase))
		&& ReplicatedTractionLeaderAccount != LeaderAccount)
	{
		ReplicatedTractionLeaderAccount = LeaderAccount;
		ForceNetUpdate();
	}
}

void AMyBondageLifeCharacter::OnRep_LegBoundType()
{
	ApplyLegBoundType();
}

void AMyBondageLifeCharacter::ApplyLegBoundType()
{
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh)
	{
		return;
	}

	UAnimInstance* Anim = BodyMesh->GetAnimInstance();
	if (!Anim)
	{
		if (UWorld* World = GetWorld())
		{
			FTimerHandle RetryHandle;
			World->GetTimerManager().SetTimer(RetryHandle, FTimerDelegate::CreateWeakLambda(this, [this]() { ApplyLegBoundType(); }), 0.25f, false);
		}
		return;
	}

	FProperty* Property = Anim->GetClass()->FindPropertyByName(TEXT("LegBoundType"));
	if (!Property)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("LegBound: anim instance %s has no 'LegBoundType' property."), *Anim->GetClass()->GetName());
		return;
	}

	if (FByteProperty* ByteProperty = CastField<FByteProperty>(Property))
	{
		ByteProperty->SetPropertyValue_InContainer(Anim, LegBoundType);
	}
	else if (FEnumProperty* EnumProperty = CastField<FEnumProperty>(Property))
	{
		if (FByteProperty* Underlying = CastField<FByteProperty>(EnumProperty->GetUnderlyingProperty()))
		{
			Underlying->SetPropertyValue_InContainer(Anim, LegBoundType);
		}
	}
	else if (FIntProperty* IntProperty = CastField<FIntProperty>(Property))
	{
		IntProperty->SetPropertyValue_InContainer(Anim, static_cast<int32>(LegBoundType));
	}
}

void AMyBondageLifeCharacter::OnRep_IgnoredRestraintSlots()
{
	ApplyRestraints();
}

bool AMyBondageLifeCharacter::IsRestraintSlotIgnored(int32 Slot) const
{
	return Slot >= 0 && Slot <= 255 && IgnoredRestraintSlots.Contains(static_cast<uint8>(Slot));
}

void AMyBondageLifeCharacter::SetIgnoredRestraintSlots(const TArray<uint8>& Slots)
{
	if (IgnoredRestraintSlots == Slots)
	{
		return;
	}

	IgnoredRestraintSlots = Slots;
	ApplyRestraints();

	if (!HasAuthority())
	{
		ServerSetIgnoredRestraintSlots(Slots);
	}
}

void AMyBondageLifeCharacter::ServerSetIgnoredRestraintSlots_Implementation(const TArray<uint8>& Slots)
{
	IgnoredRestraintSlots = Slots;
	ApplyRestraints();
}


namespace
{
	FString ReadMaterialColorHex(USkeletalMeshComponent* Component, int32 Channel)
	{
		if (!Component)
		{
			return FString();
		}

		const FName ParameterName(*FString::Printf(TEXT("Color%d"), Channel));
		for (int32 MaterialIndex = 0; MaterialIndex < Component->GetNumMaterials(); ++MaterialIndex)
		{
			UMaterialInterface* Material = Component->GetMaterial(MaterialIndex);
			if (!Material)
			{
				continue;
			}

			FLinearColor Value;
			if (Material->GetVectorParameterValue(FMaterialParameterInfo(ParameterName), Value))
			{
				return TEXT("#") + Value.ToFColor(true).ToHex().LeftChop(2);
			}
		}
		return FString();
	}
}

FString AMyBondageLifeCharacter::GetOutfitDefaultColorHex(int32 Slot, int32 Channel) const
{
	if (const TObjectPtr<USkeletalMeshComponent>* Found = OutfitComponents.Find(Slot))
	{
		return ReadMaterialColorHex(Found->Get(), Channel);
	}
	return FString();
}

FString AMyBondageLifeCharacter::GetRestraintDefaultColorHex(int32 Slot, int32 Channel) const
{
	if (const TObjectPtr<USkeletalMeshComponent>* Found = RestraintComponentsBySlot.Find(Slot))
	{
		return ReadMaterialColorHex(Found->Get(), Channel);
	}
	return FString();
}

void AMyBondageLifeCharacter::ClearOutfitColorsForUI(int32 Slot)
{
	const int32 Base = Slot * 3;
	for (int32 Offset = 0; Offset < 3; ++Offset)
	{
		const int32 Index = Base + Offset;
		if (OutfitColorHex.IsValidIndex(Index))
		{
			OutfitColorHex[Index].Reset();
		}
	}
	ApplyOutfitColors();
}

void AMyBondageLifeCharacter::ClearRestraintColorsForUI(int32 Slot)
{
	RestraintColorHex.Remove(Slot);
	ApplyRestraintColors();
}

void AMyBondageLifeCharacter::OnRep_MakeupIndex()
{
	ApplyMakeup();
}

void AMyBondageLifeCharacter::SetMakeupIndex(int32 NewMakeupIndex)
{
	const int32 Clamped = FMyBondageLifeMakeupCatalog::ClampId(NewMakeupIndex);
	MakeupIndex = Clamped;
	ApplyMakeup();
}

void AMyBondageLifeCharacter::ApplyMakeup()
{
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh)
	{
		return;
	}

	UTexture2D* FaceTexture = FMyBondageLifeMakeupCatalog::LoadFaceTexture(MakeupIndex);
	UTexture2D* FaceMask = FMyBondageLifeMakeupCatalog::LoadFaceMask(MakeupIndex);
	if (!FaceTexture)
	{
		return;
	}

	static const FName MakeupParam(TEXT("Makeup"));
	const int32 NumMaterials = BodyMesh->GetNumMaterials();
	for (int32 MaterialIndex = 0; MaterialIndex < NumMaterials; ++MaterialIndex)
	{
		UMaterialInterface* Material = BodyMesh->GetMaterial(MaterialIndex);
		if (!Material)
		{
			continue;
		}

		UTexture* Existing = nullptr;
		if (!Material->GetTextureParameterValue(FMaterialParameterInfo(MakeupParam), Existing))
		{
			continue;
		}

		UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Material);
		if (!Mid)
		{
			Mid = UMaterialInstanceDynamic::Create(Material, this);
			if (!Mid)
			{
				continue;
			}
			BodyMesh->SetMaterial(MaterialIndex, Mid);
		}
		Mid->SetTextureParameterValue(MakeupParam, FaceTexture);
		if (FaceMask)
		{
			static const FName MaskParam(TEXT("MakeupMask"));
			UTexture* ExistingMask = nullptr;
			if (Mid->GetTextureParameterValue(FMaterialParameterInfo(MaskParam), ExistingMask))
			{
				Mid->SetTextureParameterValue(MaskParam, FaceMask);
			}
		}
	}
}

void AMyBondageLifeCharacter::OnRep_EyeIndex()
{
	ApplyEye();
}

void AMyBondageLifeCharacter::SetEyeIndex(int32 NewEyeIndex)
{
	EyeIndex = FMyBondageLifeEyeCatalog::ClampId(NewEyeIndex);
	ApplyEye();
}

void AMyBondageLifeCharacter::ApplyEye()
{
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh)
	{
		return;
	}

	UTexture2D* BaseColor = FMyBondageLifeEyeCatalog::LoadBaseColor(EyeIndex);
	UTexture2D* Emissive = FMyBondageLifeEyeCatalog::LoadEmissive(EyeIndex);
	UTexture2D* UV = FMyBondageLifeEyeCatalog::LoadUV(EyeIndex);
	if (!BaseColor && !Emissive && !UV)
	{
		return;
	}

	static const FName BaseColorParam(TEXT("BaseColor"));
	static const FName EmissiveParam(TEXT("Emissive"));
	static const FName UVParam(TEXT("UV"));

	TArray<FName> SlotNames = BodyMesh->GetMaterialSlotNames();
	for (int32 MaterialIndex = 0; MaterialIndex < BodyMesh->GetNumMaterials(); ++MaterialIndex)
	{
		const FName SlotName = SlotNames.IsValidIndex(MaterialIndex) ? SlotNames[MaterialIndex] : NAME_None;
		if (!SlotName.ToString().Contains(TEXT("iri_a"), ESearchCase::IgnoreCase))
		{
			continue;
		}

		UMaterialInterface* Material = BodyMesh->GetMaterial(MaterialIndex);
		if (!Material)
		{
			continue;
		}

		UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Material);
		if (!Mid)
		{
			Mid = UMaterialInstanceDynamic::Create(Material, this);
			if (!Mid) { continue; }
			BodyMesh->SetMaterial(MaterialIndex, Mid);
		}

		if (BaseColor) { Mid->SetTextureParameterValue(BaseColorParam, BaseColor); }
		if (Emissive) { Mid->SetTextureParameterValue(EmissiveParam, Emissive); }
		if (UV) { Mid->SetTextureParameterValue(UVParam, UV); }
	}
}


void AMyBondageLifeCharacter::OnRep_BodyProportions()
{
	ApplyBodyProportions();
}

void AMyBondageLifeCharacter::SetBodyProportions(int32 NewBreast, int32 NewWaist, int32 NewThigh, int32 NewShoulder)
{
	BreastIndex = FMath::Clamp(NewBreast, 0, 3);
	WaistIndex = FMath::Clamp(NewWaist, 0, 2);
	ThighIndex = FMath::Clamp(NewThigh, 0, 2);
	// 蓝图里可能还在用 3 参数版本：此时不要动肩宽，否则每次生成角色都会把肩宽重置成 0。
	if (NewShoulder >= 0)
	{
		ShoulderIndex = FMath::Clamp(NewShoulder, 0, 1);
	}
	ApplyBodyProportions();
}

void AMyBondageLifeCharacter::ServerSetBodyProportions_Implementation(int32 NewBreast, int32 NewWaist, int32 NewThigh, int32 NewShoulder)
{
	SetBodyProportions(NewBreast, NewWaist, NewThigh, NewShoulder);
}

void AMyBondageLifeCharacter::SetButtIndex(int32 NewIndex)
{
	ButtIndex = FMath::Clamp(NewIndex, 0, 2);
	ApplyBodyProportions();
}

void AMyBondageLifeCharacter::ServerSetButtIndex_Implementation(int32 NewIndex)
{
	SetButtIndex(NewIndex);
}

void AMyBondageLifeCharacter::ApplyBodyProportions()
{
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh)
	{
		return;
	}

	UAnimInstance* Anim = BodyMesh->GetAnimInstance();
	if (!Anim)
	{
		if (UWorld* World = GetWorld())
		{
			FTimerHandle RetryHandle;
			World->GetTimerManager().SetTimer(RetryHandle, FTimerDelegate::CreateWeakLambda(this, [this]() { ApplyBodyProportions(); }), 0.25f, false);
		}
		return;
	}

	auto SetIntProperty = [Anim](const TCHAR* Name, int32 Value)
	{
		FProperty* Property = Anim->GetClass()->FindPropertyByName(Name);
		if (!Property) { return; }
		if (FIntProperty* IntProperty = CastField<FIntProperty>(Property))
		{
			IntProperty->SetPropertyValue_InContainer(Anim, Value);
		}
		else if (FByteProperty* ByteProperty = CastField<FByteProperty>(Property))
		{
			ByteProperty->SetPropertyValue_InContainer(Anim, static_cast<uint8>(Value));
		}
	};

	auto SetVectorProperty = [Anim](const TCHAR* Name, const FVector& Value)
	{
		if (FStructProperty* StructProperty = CastField<FStructProperty>(Anim->GetClass()->FindPropertyByName(Name)))
		{
			if (FVector* Target = StructProperty->ContainerPtrToValuePtr<FVector>(Anim))
			{
				Target->X = Value.X;
				Target->Y = Value.Y;
				Target->Z = Value.Z;
			}
		}
	};

	SetIntProperty(TEXT("BreastIndex"), BreastIndex);
	SetIntProperty(TEXT("WaistIndex"), WaistIndex);
	SetIntProperty(TEXT("ThighIndex"), ThighIndex);
	static constexpr float ButtScales[] = { 0.1f, 1.0f, 2.0f };
	SetVectorProperty(TEXT("ButtScale"), FVector(ButtScales[FMath::Clamp(ButtIndex, 0, 2)]));
	SetIntProperty(TEXT("IdlePoseType"), IdlePoseType);
	SetIntProperty(TEXT("WalkPoseType"), WalkPoseType);
	SetVectorProperty(TEXT("BreastScale"), GetBodyBoneScale(TEXT("breast_l"), BreastIndex, WaistIndex, ThighIndex));
	const FVector SpineScaleValue = GetBodyBoneScale(TEXT("spine_02"), BreastIndex, WaistIndex, ThighIndex);
	SetVectorProperty(TEXT("SpineScale"), SpineScaleValue);

	// 反向补偿：SpineScale 的逐轴倒数（用于抵消父骨骼缩放，让子骨骼保持原大小）。
	const FVector SpineScaleFixValue(
		SpineScaleValue.X != 0.0f ? 1.0f / SpineScaleValue.X : 1.0f,
		SpineScaleValue.Y != 0.0f ? 1.0f / SpineScaleValue.Y : 1.0f,
		SpineScaleValue.Z != 0.0f ? 1.0f / SpineScaleValue.Z : 1.0f);
	SetVectorProperty(TEXT("SpineScaleFix"), SpineScaleFixValue);
	SetVectorProperty(TEXT("NeckScale"), GetBodyBoneScale(TEXT("neck_01"), BreastIndex, WaistIndex, ThighIndex));
	SetVectorProperty(TEXT("ThighScale"), GetBodyBoneScale(TEXT("thigh_l"), BreastIndex, WaistIndex, ThighIndex));

	// 肩宽：两档（0=正常，1=小号），和上面一样通过 GetBodyBoneScale 取值。
	SetVectorProperty(TEXT("ShoulderFix"), GetBodyBoneScale(TEXT("clavicle_l"), BreastIndex, WaistIndex, ThighIndex, ShoulderIndex));
	SetVectorProperty(TEXT("ShoulderFix_Spine04"), GetBodyBoneScale(TEXT("spine_04"), BreastIndex, WaistIndex, ThighIndex, ShoulderIndex));
}

FVector AMyBondageLifeCharacter::GetBodyBoneScale(FName BoneName, int32 InBreastIndex, int32 InWaistIndex, int32 InThighIndex, int32 InShoulderIndex)
{
	const FString Name = BoneName.ToString().ToLower();
	const int32 Breast = FMath::Clamp(InBreastIndex, 0, 3);
	const int32 Waist = FMath::Clamp(InWaistIndex, 0, 2);
	const int32 Thigh = FMath::Clamp(InThighIndex, 0, 2);
	const int32 Shoulder = FMath::Clamp(InShoulderIndex, 0, 1);

	if (Name == TEXT("breast_l") || Name == TEXT("breast_r"))
	{
		static const float BreastScale[] = { 0.9f, 1.0f, 1.1f, 1.3f };
		const float S = BreastScale[Breast];
		return FVector(S, S, S);
	}

	if (Name == TEXT("spine_02"))
	{
		if (Waist == 0) { return FVector(1.0f, 0.9f, 0.9f); }
		if (Waist == 2) { return FVector(1.0f, 1.1f, 1.1f); }
		return FVector(1.0f, 1.0f, 1.0f);
	}

	if (Name == TEXT("neck_01"))
	{
		// Component Space + Replace 是"绝对缩放"：neck 固定 1，头部就保持正常大小。
		return FVector(1.0f, 1.0f, 1.0f);
		return FVector(1.0f, 1.0f, 1.0f);
	}

	if (Name == TEXT("clavicle_l") || Name == TEXT("clavicle_r") || Name == TEXT("shoulder"))
	{
		return Shoulder == 1 ? FVector(0.9f, 1.0f, 1.0f) : FVector(1.0f, 1.0f, 1.0f);
	}

	if (Name == TEXT("spine_04"))
	{
		return Shoulder == 1 ? FVector(1.0f, 1.0f, 0.9f) : FVector(1.0f, 1.0f, 1.0f);
	}

	if (Name == TEXT("thigh_l") || Name == TEXT("thigh_r"))
	{
		if (Thigh == 0) { return FVector(1.0f, 0.9f, 0.9f); }
		if (Thigh == 2) { return FVector(1.0f, 1.1f, 1.1f); }
		return FVector(1.0f, 1.0f, 1.0f);
	}

	return FVector(1.0f, 1.0f, 1.0f);
}


void AMyBondageLifeCharacter::OnRep_SkinColorIndex()
{
	ApplySkinColor();
}

void AMyBondageLifeCharacter::SetSkinColorIndex(int32 NewIndex)
{
	SkinColorIndex = FMyBondageLifeSkinColorCatalog::ClampId(NewIndex);
	ApplySkinColor();
}

void AMyBondageLifeCharacter::ApplySkinColor()
{
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh) { return; }

	UTexture2D* BodyTexture = FMyBondageLifeSkinColorCatalog::LoadBodyTexture(SkinColorIndex);
	UTexture2D* HeadTexture = FMyBondageLifeSkinColorCatalog::LoadHeadTexture(SkinColorIndex);
	if (!BodyTexture && !HeadTexture) { return; }

	static const FName SkinBaseParam(TEXT("SkinBase"));
	auto ApplyTexture = [this](UMaterialInterface* Material, UTexture2D* Texture) -> UMaterialInstanceDynamic*
	{
		UTexture* Existing = nullptr;
		if (!Material || !Texture || !Material->GetTextureParameterValue(FMaterialParameterInfo(SkinBaseParam), Existing))
		{
			return nullptr;
		}
		auto* Mid = Cast<UMaterialInstanceDynamic>(Material);
		if (!Mid)
		{
			Mid = UMaterialInstanceDynamic::Create(Material, this);
		}
		if (Mid)
		{
			Mid->SetTextureParameterValue(SkinBaseParam, Texture);
		}
		return Mid;
	};

	TArray<FName> SlotNames = BodyMesh->GetMaterialSlotNames();

	for (int32 MaterialIndex = 0; MaterialIndex < BodyMesh->GetNumMaterials(); ++MaterialIndex)
	{
		const FName SlotName = SlotNames.IsValidIndex(MaterialIndex) ? SlotNames[MaterialIndex] : NAME_None;
		const FString SlotText = SlotName.ToString().ToLower();

		UTexture2D* Target = nullptr;
		if (SlotText.Contains(TEXT("head")) || SlotName == EarSkinSlot) { Target = HeadTexture; }
		else if (SlotText.Contains(TEXT("upbody")) || SlotText.Contains(TEXT("leg")) || SlotText.Contains(TEXT("yatoe"))
			|| SlotText.Contains(TEXT("feet")) || SlotText.Contains(TEXT("hand")))
		{
			Target = BodyTexture;
		}
		if (!Target) { continue; }

		if (SlotName == EarSkinSlot)
		{
			if (auto* EarMaterial = Cast<UMaterialInstanceDynamic>(SkinBodyMaterials.FindRef(EarSkinSlot).Get()))
			{
				EarMaterial->SetTextureParameterValue(SkinBaseParam, Target);
			}
			continue;
		}

		if (auto* Mid = ApplyTexture(BodyMesh->GetMaterial(MaterialIndex), Target))
		{
			BodyMesh->SetMaterial(MaterialIndex, Mid);
		}
	}

	const auto* Shoes = OutfitComponents.Find(10);
	USkeletalMeshComponent* ShoeMesh = Shoes ? Shoes->Get() : nullptr;
	if (!ShoeMesh || !BodyTexture)
	{
		return;
	}
	auto* BaseMaterials = OutfitBaseMaterials.Find(ShoeMesh);
	const TArray<FName> ShoeSlots = ShoeMesh->GetMaterialSlotNames();
	for (int32 Index = 0; Index < ShoeSlots.Num(); ++Index)
	{
		if (ShoeSlots[Index] != TEXT("feet") && ShoeSlots[Index] != TEXT("body_feet"))
		{
			continue;
		}
		UMaterialInterface* Material = ShoeMesh->GetMaterial(Index);
		if (HiddenBodyMaterial && Material == HiddenBodyMaterial.Get())
		{
			// Update the material that will be restored when the feet are unhidden.
			if (BaseMaterials && BaseMaterials->IsValidIndex(Index))
			{
				if (auto* Mid = ApplyTexture((*BaseMaterials)[Index].Get(), BodyTexture))
				{
					(*BaseMaterials)[Index] = Mid;
				}
			}
		}
		else if (auto* Mid = ApplyTexture(Material, BodyTexture))
		{
			ShoeMesh->SetMaterial(Index, Mid);
		}
	}
}

// ---------------------------------------------------------------------------
// 堵嘴音效
// ---------------------------------------------------------------------------
bool AMyBondageLifeCharacter::CanPlayGagSound() const
{
	if (!bRestraintInGag)
	{
		return false;
	}

	bool bHasEligibleGag = false;
	for (int32 Index = 0; Index < RestraintItemIds.Num(); ++Index)
	{
		const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(RestraintItemIds[Index]);
		if (!Item || !Item->bInGag)
		{
			continue;
		}
		// A powered-off gag is silent, just like its other effects.
		if (RestraintOnStates.IsValidIndex(Index) && RestraintOnStates[Index] == 0)
		{
			continue;
		}
		// Enum_GagType: 5 = 密封头套，11 = 密封头套XL —— 这两种不播放堵嘴音。
		if (Item->bHasGagType && (Item->GagType == 5 || Item->GagType == 11))
		{
			return false;
		}
		bHasEligibleGag = true;
	}
	return bHasEligibleGag;
}

void AMyBondageLifeCharacter::TryPlayGaggedChatSound()
{
	if (!HasAuthority() || !CanPlayGagSound())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	if (LastGagChatSoundTime >= 0.0f && (Now - LastGagChatSoundTime) < 5.0f)
	{
		return;
	}
	LastGagChatSoundTime = Now;
	MulticastPlayGagSound(GetActorLocation());
}

void AMyBondageLifeCharacter::ServerPlayGagSoundForStruggle_Implementation()
{
	if (!HasAuthority() || !CanPlayGagSound())
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		LastGagChatSoundTime = World->GetTimeSeconds();
	}
	MulticastPlayGagSound(GetActorLocation());
}

void AMyBondageLifeCharacter::MulticastPlayGagSound_Implementation(FVector Location)
{
	if (GagSoundCue)
	{
		UGameplayStatics::PlaySoundAtLocation(this, GagSoundCue, Location);
	}
}
void AMyBondageLifeCharacter::OnRep_EmoteIgnoreHeel()
{
	RefreshMeshPlacement();
}
void AMyBondageLifeCharacter::StartEmoteSound(const FString& SoundPath)
{
	StopEmoteSound();

	if (SoundPath.IsEmpty())
	{
		return;
	}
	USoundCue* Cue = LoadObject<USoundCue>(nullptr, *SoundPath);
	if (!Cue)
	{
		return;
	}

	EmoteAudioComponent = UGameplayStatics::SpawnSoundAtLocation(
		this, Cue, GetActorLocation(), FRotator::ZeroRotator, 1.0f, 1.0f, 0.0f, nullptr, nullptr, false);
	if (!EmoteAudioComponent)
	{
		return;
	}

	bEmoteSoundWanted = true;
	EmoteAudioComponent->bAutoDestroy = false;
	EmoteAudioComponent->OnAudioFinished.AddDynamic(this, &AMyBondageLifeCharacter::HandleEmoteSoundFinished);
	EmoteAudioComponent->Play();
}

void AMyBondageLifeCharacter::StopEmoteSound()
{
	bEmoteSoundWanted = false;
	if (EmoteAudioComponent)
	{
		EmoteAudioComponent->OnAudioFinished.RemoveAll(this);
		EmoteAudioComponent->Stop();
		EmoteAudioComponent->DestroyComponent();
		EmoteAudioComponent = nullptr;
	}
}

void AMyBondageLifeCharacter::HandleEmoteSoundFinished()
{
	// SoundCue 不一定带 Loop 节点：播完就重新播，保证表情期间一直循环。
	if (bEmoteSoundWanted && EmoteAudioComponent)
	{
		EmoteAudioComponent->Play();
	}
}
FName AMyBondageLifeCharacter::GetRestraintItemIdForSlot(int32 Slot) const
{
	const int32 Index = RestraintSlots.IndexOfByKey(Slot);
	if (Index != INDEX_NONE && RestraintItemIds.IsValidIndex(Index))
	{
		return RestraintItemIds[Index];
	}
	return NAME_None;
}

bool AMyBondageLifeCharacter::IsRestraintItemWorn(FName ItemId) const
{
	return ItemId != NAME_None && RestraintItemIds.Contains(ItemId);
}

void AMyBondageLifeCharacter::OnRep_InPetMode()
{
	RefreshMeshPlacement();
	ApplyPetCameraOffset();
	ApplyMoveSpeed();
	OnPetModeChanged(bInPetMode);
}

void AMyBondageLifeCharacter::ApplyPetCameraOffset()
{
	USpringArmComponent* Boom = GetCameraBoom();
	if (!Boom)
	{
		return;
	}
	if (!bCameraBoomBaseCached)
	{
		DefaultCameraBoomLocation = Boom->GetRelativeLocation();
		bCameraBoomBaseCached = true;
	}

	FVector Location = DefaultCameraBoomLocation;
	if (bInPetMode && !bSitting)
	{
		Location.Z -= 50.0f;
	}
	Boom->SetRelativeLocation(Location);
	if (bSitting)
	{
		Boom->TargetOffset = FVector(0.0f, 0.0f, bInPetMode ? 0.0f : SittingOffset);
	}
}


void AMyBondageLifeCharacter::OnRep_PoseTypes()
{
	ApplyBodyProportions();
}

void AMyBondageLifeCharacter::SetPoseTypes(int32 InIdlePose, int32 InWalkPose)
{
	IdlePoseType = FMath::Clamp(InIdlePose, 0, 2);
	WalkPoseType = FMath::Clamp(InWalkPose, 0, 1);
	ApplyBodyProportions();

	if (!HasAuthority())
	{
		ServerSetPoseTypes(IdlePoseType, WalkPoseType);
	}
}

void AMyBondageLifeCharacter::ServerSetPoseTypes_Implementation(int32 InIdlePose, int32 InWalkPose)
{
	SetPoseTypes(InIdlePose, InWalkPose);
}
