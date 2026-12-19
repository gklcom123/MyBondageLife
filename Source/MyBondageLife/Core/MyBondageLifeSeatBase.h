// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MyBondageLifeSeatBase.generated.h"

class USceneComponent;
class AMyBondageLifeCharacter;

/** Shared parent for chairs and benches. Child Blueprints place the mesh and seat points. */
UCLASS(Abstract, Blueprintable)
class MYBONDAGELIFE_API AMyBondageLifeSeatBase : public AActor
{
	GENERATED_BODY()

public:
	/** Returns the first configured sit point for existing Blueprint callers. */
	UFUNCTION(BlueprintPure, Category = "Seat")
	USceneComponent* GetSitPoint() const;

	/** Numbered SitPoint_0, SitPoint_1, ... take precedence over the legacy single SitPoint. */
	UFUNCTION(BlueprintPure, Category = "Seat")
	TArray<USceneComponent*> GetSitPoints() const;

	USceneComponent* FindExitPoint() const;

	/** Finds the closest unoccupied point and updates the distance limit for subsequent seats. */
	const USceneComponent* FindClosestAvailableSitPoint(const AMyBondageLifeCharacter& Character, double& MaxDistanceSquared) const;

	static constexpr double InteractionDistanceSquared = 100.0 * 100.0;

	double GetSitOffset() const { return SitOffset; }

protected:
	/** Vertical adjustment of the seated character's mesh, in centimeters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seat")
	double SitOffset = 0.0;
};
