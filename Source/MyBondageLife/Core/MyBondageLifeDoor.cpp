// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeDoor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

AMyBondageLifeDoor::AMyBondageLifeDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.TickInterval = 0.0f;
	bReplicates = true;
	SetReplicateMovement(false);

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("DoorRoot"));
	SetRootComponent(Root);
}

void AMyBondageLifeDoor::BeginPlay()
{
	Super::BeginPlay();

	CacheDoorParts();

	// 出生时直接按当前状态摆好，不播过渡。
	OpenAlpha = bOpen ? 1.0f : 0.0f;
	TargetOpenAlpha = OpenAlpha;
	bPivotReady = true;
	UpdatePivotTransform();
	ApplyDoorCollision(!bOpen);
}

void AMyBondageLifeDoor::CacheDoorParts()
{
	if (bPartsCached)
	{
		return;
	}
	bPartsCached = true;

	// 约定：蓝图里把门轴场景组件命名为 DoorPivot（或用 Tag "DoorPivot"）；
	// 都找不到时退化为根组件下的第一个场景组件。
	CachedPivot = nullptr;
	TArray<USceneComponent*> Components;
	GetComponents<USceneComponent>(Components);
	for (USceneComponent* Component : Components)
	{
		if (!Component || Component == GetRootComponent())
		{
			continue;
		}
		if (Component->GetFName() == TEXT("DoorPivot") || Component->ComponentHasTag(TEXT("DoorPivot")))
		{
			CachedPivot = Component;
			break;
		}
	}
	if (!CachedPivot)
	{
		for (USceneComponent* Component : Components)
		{
			if (Component && Component != GetRootComponent())
			{
				CachedPivot = Component;
				break;
			}
		}
	}

	if (CachedPivot)
	{
		ClosedPivotRotation = CachedPivot->GetRelativeRotation();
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
	const bool bChanged = bOpen != bNewOpen;
	bOpen = bNewOpen;

	CacheDoorParts();
	TargetOpenAlpha = bOpen ? 1.0f : 0.0f;

	if (!bPivotReady || !bChanged)
	{
		OpenAlpha = TargetOpenAlpha;
		bPivotReady = true;
		UpdatePivotTransform();
		ApplyDoorCollision(!bOpen);
		return;
	}

	// 开门立刻放行；关门等旋转结束再恢复碰撞。
	if (bOpen)
	{
		ApplyDoorCollision(false);
		bPendingBlockCollision = false;
	}
	else
	{
		bPendingBlockCollision = true;
	}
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

	TargetOpenAlpha = bOpen ? 1.0f : 0.0f;
	// 拉取/复制到的初始状态直接摆好，不做过渡动画。
	OpenAlpha = TargetOpenAlpha;
	bPivotReady = true;
	UpdatePivotTransform();
	ApplyDoorCollision(!bOpen);
	bPendingBlockCollision = false;
}

void AMyBondageLifeDoor::UpdatePivotTransform()
{
	if (!CachedPivot)
	{
		return;
	}
	const FRotator Target = ClosedPivotRotation + FRotator(0.0f, 90.0f * OpenAlpha, 0.0f);
	CachedPivot->SetRelativeRotation(Target);
}

void AMyBondageLifeDoor::ApplyDoorCollision(bool bBlock)
{
	for (int32 Index = 0; Index < DoorMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Mesh = DoorMeshes[Index].Get();
		if (!Mesh)
		{
			continue;
		}

		if (!bBlock)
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

void AMyBondageLifeDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bPivotReady || !CachedPivot)
	{
		return;
	}
	if (FMath::IsNearlyEqual(OpenAlpha, TargetOpenAlpha, 0.001f))
	{
		if (bPendingBlockCollision)
		{
			OpenAlpha = TargetOpenAlpha;
			UpdatePivotTransform();
			ApplyDoorCollision(true);
			bPendingBlockCollision = false;
		}
		return;
	}

	const float Speed = OpenCloseDuration > KINDA_SMALL_NUMBER
		? 1.0f / OpenCloseDuration
		: 1000000.0f;
	OpenAlpha = FMath::FInterpConstantTo(OpenAlpha, TargetOpenAlpha, DeltaSeconds, Speed);
	UpdatePivotTransform();

	if (FMath::IsNearlyEqual(OpenAlpha, TargetOpenAlpha, 0.001f) && bPendingBlockCollision)
	{
		OpenAlpha = TargetOpenAlpha;
		UpdatePivotTransform();
		ApplyDoorCollision(true);
		bPendingBlockCollision = false;
	}
}

void AMyBondageLifeDoor::OnRep_Open()
{
	CacheDoorParts();

	const float NewTarget = bOpen ? 1.0f : 0.0f;
	if (!bPivotReady)
	{
		OpenAlpha = NewTarget;
		TargetOpenAlpha = NewTarget;
		bPivotReady = true;
		UpdatePivotTransform();
		ApplyDoorCollision(!bOpen);
		return;
	}

	TargetOpenAlpha = NewTarget;
	if (bOpen)
	{
		ApplyDoorCollision(false);
		bPendingBlockCollision = false;
	}
	else
	{
		bPendingBlockCollision = true;
	}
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
