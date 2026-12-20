// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeFurnitureBase.h"
#include "MyBondageLifeCharacter.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"

#include "Components/SceneComponent.h"

#include "UObject/Class.h"

AMyBondageLifeFurnitureBase::AMyBondageLifeFurnitureBase()
{
	PrimaryActorTick.bCanEverTick = false;
	// 父类不创建任何组件：InteractionPoint 由子蓝图放置后赋给变量。
}

void AMyBondageLifeFurnitureBase::AdaptToOccupant(AMyBondageLifeCharacter* Occupant)
{
	if (!ScaleAdapt || !Occupant || !GetRootComponent())
	{
		return;
	}
	if (!OriginalScale.IsSet())
	{
		OriginalScale = GetActorScale3D();
		if (GetRootComponent()->Mobility != EComponentMobility::Movable)
		{
			GetRootComponent()->SetMobility(EComponentMobility::Movable);
		}
	}
	ScaleOccupant = Occupant;
	const FVector TargetScale = OriginalScale.GetValue() * FMath::Clamp(Occupant->GetHeightScale(), 0.5f, 2.0f);
	if (!GetActorScale3D().Equals(TargetScale))
	{
		SetActorScale3D(TargetScale);
	}
}

void AMyBondageLifeFurnitureBase::ReleaseOccupantScale(const AMyBondageLifeCharacter* Occupant)
{
	// A previous occupant can leave after the next occupant has already replicated.
	if (OriginalScale.IsSet() && ScaleOccupant.Get(true) == Occupant)
	{
		SetActorScale3D(OriginalScale.GetValue());
		OriginalScale.Reset();
		ScaleOccupant.Reset();
	}
}

USceneComponent* AMyBondageLifeFurnitureBase::GetInteractionCameraComponent() const
{
	if (InteractionCameraOverride)
	{
		return InteractionCameraOverride;
	}

	// 优先：组件名包含 InteractionCamera；否则用第一个 CameraComponent 兜底。
	TArray<UActorComponent*> AllComponents;
	GetComponents(AllComponents);

	USceneComponent* FirstCamera = nullptr;
	for (UActorComponent* Component : AllComponents)
	{
		USceneComponent* Scene = Cast<USceneComponent>(Component);
		if (!Scene)
		{
			continue;
		}

		if (Scene->GetName().Contains(TEXT("InteractionCamera"), ESearchCase::IgnoreCase))
		{
			return Scene;
		}
		if (!FirstCamera && Scene->IsA<UCameraComponent>())
		{
			FirstCamera = Scene;
		}
	}

	return FirstCamera;
}

FTransform AMyBondageLifeFurnitureBase::GetInteractionTransform() const
{
	USceneComponent* Point = InteractionPointOverride;
	if (!Point)
	{
		TArray<USceneComponent*> Components;
		GetComponents<USceneComponent>(Components);
		for (USceneComponent* Component : Components)
		{
			if (Component && Component->GetName().Equals(TEXT("InteractionPoint"), ESearchCase::IgnoreCase))
			{
				Point = Component;
				break;
			}
	}
	}

	if (Point)
	{
		return Point->GetComponentTransform();
	}
	return GetActorTransform();
}

FString AMyBondageLifeFurnitureBase::GetFurnitureKey() const
{
	return FurnitureId.IsNone() ? GetName() : FurnitureId.ToString();
}

AMyBondageLifeFurnitureBase* AMyBondageLifeFurnitureBase::FindByKey(UWorld* World, const FString& Key)
{
	if (World && !Key.IsEmpty())
	{
		for (TActorIterator<AMyBondageLifeFurnitureBase> It(World); It; ++It)
		{
			if (IsValid(*It) && It->GetFurnitureKey().Equals(Key, ESearchCase::IgnoreCase))
			{
				return *It;
			}
		}
	}
	return nullptr;
}

const USceneComponent* AMyBondageLifeFurnitureBase::FindExitPoint() const
{
	TInlineComponentArray<USceneComponent*> Components(this);
	for (const USceneComponent* Component : Components)
	{
		if (IsValid(Component) && (Component->GetFName() == TEXT("ExitPoint")
			|| Component->GetName().Equals(TEXT("ExitPoint_GEN_VARIABLE"), ESearchCase::IgnoreCase)))
		{
			return Component;
		}
	}
	return nullptr;
}

FVector AMyBondageLifeFurnitureBase::GetInteractionLocation() const
{
	return GetInteractionTransform().GetLocation();
}
TArray<FString> AMyBondageLifeFurnitureBase::GetRestraintSlotOptions() const
{
	TArray<FString> Options;
	if (const UEnum* Enum = LoadObject<UEnum>(nullptr, TEXT("/Game/DataTable/Enum_RestraintSlot.Enum_RestraintSlot")))
	{
		for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
		{
			Options.Add(Enum->GetDisplayNameTextByIndex(Index).ToString());
		}
	}
	return Options;
}

TArray<uint8> AMyBondageLifeFurnitureBase::GetIgnoredRestraintSlots() const
{
	TArray<uint8> Result;
	UEnum* Enum = LoadObject<UEnum>(nullptr, TEXT("/Game/DataTable/Enum_RestraintSlot.Enum_RestraintSlot"));
	if (!Enum)
	{
		return Result;
	}

	for (const FName& SlotName : IgnoreRestraintPart)
	{
		if (SlotName.IsNone())
		{
			continue;
		}

		for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
		{
			const FString DisplayName = Enum->GetDisplayNameTextByIndex(Index).ToString();
			const FString InternalName = Enum->GetNameStringByIndex(Index);
			if (DisplayName == SlotName.ToString() || InternalName == SlotName.ToString())
			{
				Result.Add(static_cast<uint8>(Index));
				break;
			}
		}
	}
	return Result;
}
