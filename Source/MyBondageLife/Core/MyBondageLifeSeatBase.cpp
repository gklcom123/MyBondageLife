// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeSeatBase.h"

#include "Components/SceneComponent.h"
#include "EngineUtils.h"
#include "MyBondageLifeCharacter.h"

USceneComponent* AMyBondageLifeSeatBase::FindExitPoint() const
{
	TInlineComponentArray<USceneComponent*> Components(this);
	for (USceneComponent* Component : Components)
	{
		if (IsValid(Component) && (Component->GetFName() == TEXT("ExitPoint")
			|| Component->GetFName() == TEXT("ExitPoint_GEN_VARIABLE")))
		{
			return Component;
		}
	}
	return nullptr;
}

USceneComponent* AMyBondageLifeSeatBase::GetSitPoint() const
{
	const TArray<USceneComponent*> Points = GetSitPoints();
	return Points.IsEmpty() ? nullptr : Points[0];
}

TArray<USceneComponent*> AMyBondageLifeSeatBase::GetSitPoints() const
{
	static const FName SitPointName(TEXT("SitPoint"));
	TArray<USceneComponent*> Points;
	USceneComponent* LegacyPoint = nullptr;
	TInlineComponentArray<USceneComponent*> Components(this);
	for (USceneComponent* Component : Components)
	{
		if (!IsValid(Component))
		{
			continue;
		}

		const FName Name = Component->GetFName();
		if (!Name.IsEqual(SitPointName, ENameCase::IgnoreCase, false))
		{
			continue;
		}
		if (Name == SitPointName)
		{
			LegacyPoint = Component;
		}
		else
		{
			Points.Add(Component);
		}
	}
	if (Points.IsEmpty() && LegacyPoint)
	{
		Points.Add(LegacyPoint);
	}
	Points.Sort([](const USceneComponent& A, const USceneComponent& B)
	{
		return A.GetFName().GetNumber() < B.GetFName().GetNumber();
	});
	return Points;
}

const USceneComponent* AMyBondageLifeSeatBase::FindClosestAvailableSitPoint(
	const AMyBondageLifeCharacter& Character, double& MaxDistanceSquared) const
{
	const FVector Location = Character.GetActorLocation();
	const TArray<USceneComponent*> Points = GetSitPoints();
	if (!Points.ContainsByPredicate([&](const USceneComponent* Point)
	{
		return FVector::DistSquared(Location, Point->GetComponentLocation()) < MaxDistanceSquared;
	}))
	{
		return nullptr;
	}

	TSet<FName> OccupiedPoints;
	for (TActorIterator<AMyBondageLifeCharacter> It(GetWorld()); It; ++It)
	{
		if (IsValid(*It) && *It != &Character && It->GetOccupiedSeat() == this)
		{
			OccupiedPoints.Add(It->GetOccupiedSeatPoint());
		}
	}

	const USceneComponent* Closest = nullptr;
	for (const USceneComponent* Point : Points)
	{
		const double DistanceSquared = FVector::DistSquared(Location, Point->GetComponentLocation());
		if (DistanceSquared < MaxDistanceSquared && !OccupiedPoints.Contains(Point->GetFName()))
		{
			MaxDistanceSquared = DistanceSquared;
			Closest = Point;
		}
	}
	return Closest;
}
