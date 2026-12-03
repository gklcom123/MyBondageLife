// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeDoor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

AMyBondageLifeDoor::AMyBondageLifeDoor()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(false);

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("DoorRoot"));
	SetRootComponent(Root);
}

void AMyBondageLifeDoor::BeginPlay()
{
	Super::BeginPlay();

	CacheDoorParts();
	RefreshDoorVisuals();
}

void AMyBondageLifeDoor::CacheDoorParts()
{
	if (bPartsCached)
	{
		return;
	}
	bPartsCached = true;

	if (!DoorPivot)
	{
		// 默认约定：蓝图里把门轴场景组件命名为 DoorPivot。
		TArray<USceneComponent*> Components;
		GetComponents<USceneComponent>(Components);
		for (USceneComponent* Component : Components)
		{
			if (Component && Component->GetFName() == TEXT("DoorPivot"))
			{
				DoorPivot = Component;
				break;
			}
		}
	}

	if (DoorPivot)
	{
		ClosedPivotRotation = DoorPivot->GetRelativeRotation();
	}

	DoorMeshes.Reset();
	DoorMeshProfiles.Reset();

	TArray<UStaticMeshComponent*> Meshes;
	GetComponents<UStaticMeshComponent>(Meshes);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (!Mesh || !Mesh->ComponentHasTag(TEXT("door")))
		{
			continue;
		}
		DoorMeshes.Add(Mesh);
		DoorMeshProfiles.Add(Mesh->GetCollisionProfileName());
	}
}

void AMyBondageLifeDoor::ApplyOpenState(bool bNewOpen)
{
	bOpen = bNewOpen;
	CacheDoorParts();
	RefreshDoorVisuals();
}

void AMyBondageLifeDoor::ApplyLockedState(bool bNewLocked)
{
	bLocked = bNewLocked;
}

void AMyBondageLifeDoor::ApplyStateLocal(bool bNewOpen, bool bNewLocked)
{
	bOpen = bNewOpen;
	bLocked = bNewLocked;
	CacheDoorParts();
	RefreshDoorVisuals();
}
void AMyBondageLifeDoor::RefreshDoorVisuals()
{
	CacheDoorParts();

	if (DoorPivot)
	{
		const FRotator Target = bOpen
			? ClosedPivotRotation + FRotator(0.0f, 90.0f, 0.0f)
			: ClosedPivotRotation;
		DoorPivot->SetRelativeRotation(Target);
	}

	for (int32 Index = 0; Index < DoorMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Mesh = DoorMeshes[Index].Get();
		if (!Mesh)
		{
			continue;
		}

		if (bOpen)
		{
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		else if (DoorMeshProfiles.IsValidIndex(Index))
		{
			Mesh->SetCollisionProfileName(DoorMeshProfiles[Index]);
		}
		else
		{
			Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}
	}
}

void AMyBondageLifeDoor::OnRep_Open()
{
	CacheDoorParts();
	RefreshDoorVisuals();
}

void AMyBondageLifeDoor::OnRep_Locked()
{
	// 锁状态只影响交互提示，不改门体外观。
}

void AMyBondageLifeDoor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AMyBondageLifeDoor, bOpen);
	DOREPLIFETIME(AMyBondageLifeDoor, bLocked);
}
