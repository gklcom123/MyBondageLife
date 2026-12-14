// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeSeatBase.h"

#include "Components/SceneComponent.h"

USceneComponent* AMyBondageLifeSeatBase::GetSitPoint() const
{
	static const FName SitPointName(TEXT("SitPoint"));
	TInlineComponentArray<USceneComponent*> Components(this);
	for (USceneComponent* Component : Components)
	{
		if (IsValid(Component) && Component->GetFName() == SitPointName)
		{
			return Component;
		}
	}
	return nullptr;
}
