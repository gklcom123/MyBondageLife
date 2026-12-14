// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyBondageLifeCharacter.h"

#include "CableComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/MyBondageLifeFurnitureBase.h"
#include "EngineUtils.h"
#include "TimerManager.h"

namespace
{
	FName ReadSocketProperty(const FProperty* Property, const AActor& Actor)
	{
		if (const FNameProperty* NameProperty = CastField<FNameProperty>(Property))
		{
			return NameProperty->GetPropertyValue_InContainer(&Actor);
		}
		if (const FStrProperty* StringProperty = CastField<FStrProperty>(Property))
		{
			return FName(*StringProperty->GetPropertyValue_InContainer(&Actor));
		}
		if (const FTextProperty* TextProperty = CastField<FTextProperty>(Property))
		{
			return FName(*TextProperty->GetPropertyValue_InContainer(&Actor).ToString());
		}
		return NAME_None;
	}

	FName ReadSocketTag(const TArray<FName>& Tags)
	{
		for (const FName Tag : Tags)
		{
			const FString Text = Tag.ToString();
			if (Text.StartsWith(TEXT("Slot:")) && Text.Len() > 5)
			{
				return FName(*Text.Mid(5));
			}
			if (Text.Contains(TEXT("hanging")))
			{
				return Tag;
			}
		}
		return NAME_None;
	}

	FName GetHangingCableSocket(const AActor& Actor, const UCableComponent& Cable)
	{
		const FName Exact = ReadSocketProperty(Actor.GetClass()->FindPropertyByName(TEXT("HangingSlotName")), Actor);
		if (!Exact.IsNone())
		{
			return Exact;
		}

		for (TFieldIterator<FProperty> It(Actor.GetClass()); It; ++It)
		{
			const FString PropertyName = It->GetName();
			if (PropertyName.Contains(TEXT("HangingSlot")) || PropertyName.Contains(TEXT("SlotName")))
			{
				const FName Socket = ReadSocketProperty(*It, Actor);
				if (!Socket.IsNone())
				{
					return Socket;
				}
			}
		}

		const FName ActorSocket = ReadSocketTag(Actor.Tags);
		if (!ActorSocket.IsNone())
		{
			return ActorSocket;
		}
		const FName ComponentSocket = ReadSocketTag(Cable.ComponentTags);
		return ComponentSocket.IsNone() ? FName(TEXT("hand_r")) : ComponentSocket;
	}

	bool IsHangingCableActor(const AActor& Actor)
	{
		for (const UClass* Class = Actor.GetClass(); Class && Class != AActor::StaticClass(); Class = Class->GetSuperClass())
		{
			if (Class->GetName().Contains(TEXT("HangingCable")))
			{
				return true;
			}
		}
		return false;
	}

	bool BelongsToFurniture(const AActor& Actor, const AMyBondageLifeFurnitureBase& Furniture)
	{
		const AActor* Parent = Actor.GetAttachParentActor();
		const AActor* Owner = Actor.GetOwner();
		if (Parent == &Furniture || Owner == &Furniture)
		{
			return true;
		}
		if (Cast<AMyBondageLifeFurnitureBase>(Parent) || Cast<AMyBondageLifeFurnitureBase>(Owner))
		{
			return false;
		}
		return FVector::DistSquared(Actor.GetActorLocation(), Furniture.GetActorLocation()) < FMath::Square(250.0);
	}
}

void AMyBondageLifeCharacter::OnRep_HangingCableFurnitureKey()
{
	GetWorldTimerManager().ClearTimer(HangingCableRefreshTimer);
	RestoreHangingCables();
	HangingCableFurniture.Reset();

	if (HangingCableFurnitureKey.IsEmpty() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	RefreshHangingCables();
	// The pawn can replicate before the furniture or its child actors stream in.
	GetWorldTimerManager().SetTimer(HangingCableRefreshTimer, this,
		&AMyBondageLifeCharacter::RefreshHangingCables, 1.0f, true);
}

void AMyBondageLifeCharacter::RefreshHangingCables()
{
	USkeletalMeshComponent* CharacterMesh = GetMesh();
	UWorld* World = GetWorld();
	if (!IsValid(CharacterMesh) || !World)
	{
		return;
	}

	if (!HangingCableFurniture.IsValid())
	{
		RestoreHangingCables();
		for (TActorIterator<AMyBondageLifeFurnitureBase> It(World); It; ++It)
		{
			if (IsValid(*It) && It->GetFurnitureKey().Equals(HangingCableFurnitureKey, ESearchCase::IgnoreCase))
			{
				HangingCableFurniture = *It;
				break;
			}
		}
	}
	const AMyBondageLifeFurnitureBase* Furniture = HangingCableFurniture.Get();
	if (!Furniture)
	{
		return;
	}

	HangingCableBindings.RemoveAll([](const FHangingCableBinding& Binding) { return !Binding.Cable.IsValid(); });
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		const AActor* Actor = *It;
		if (!IsValid(Actor) || !BelongsToFurniture(*Actor, *Furniture) || !IsHangingCableActor(*Actor))
		{
			continue;
		}

		TInlineComponentArray<UCableComponent*> Cables(Actor);
		for (UCableComponent* Cable : Cables)
		{
			if (!IsValid(Cable))
			{
				continue;
			}

			const USceneComponent* Target = Cable->GetAttachedComponent();
			if (Target == CharacterMesh || (Target && Cast<AMyBondageLifeCharacter>(Target->GetOwner())))
			{
				continue;
			}

			if (!HangingCableBindings.ContainsByPredicate([Cable](const FHangingCableBinding& Binding)
			{
				return Binding.Cable.Get() == Cable;
			}))
			{
				HangingCableBindings.Add({Cable, Cable->AttachEndTo, Cable->AttachEndToSocketName, Cable->EndLocation, Cable->bAttachEnd});
			}
			Cable->SetAttachEndToComponent(CharacterMesh, GetHangingCableSocket(*Actor, *Cable));
			Cable->EndLocation = FVector::ZeroVector;
			Cable->bAttachEnd = true;
		}
	}
}

void AMyBondageLifeCharacter::RestoreHangingCables()
{
	for (const FHangingCableBinding& Binding : HangingCableBindings)
	{
		UCableComponent* Cable = Binding.Cable.Get();
		if (Cable && Cable->GetAttachedComponent() == GetMesh())
		{
			Cable->AttachEndTo = Binding.OriginalTarget;
			Cable->AttachEndToSocketName = Binding.OriginalSocket;
			Cable->EndLocation = Binding.OriginalEndLocation;
			Cable->bAttachEnd = Binding.bOriginallyAttached;
		}
	}
	HangingCableBindings.Reset();
}

void AMyBondageLifeCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(LibidoGaspingTimer);
	GetWorldTimerManager().ClearTimer(HangingCableRefreshTimer);
	RestoreHangingCables();
	Super::EndPlay(EndPlayReason);
}
