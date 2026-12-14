// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MyBondageLifeSeatBase.generated.h"

class USceneComponent;

/** Shared parent for ordinary chairs and benches. Child Blueprints supply their mesh and SitPoint. */
UCLASS(Abstract, Blueprintable)
class MYBONDAGELIFE_API AMyBondageLifeSeatBase : public AActor
{
	GENERATED_BODY()

public:
	/** Returns the child Blueprint's SitPoint, which defines where the character sits and faces. */
	UFUNCTION(BlueprintPure, Category = "Seat")
	USceneComponent* GetSitPoint() const;

	double GetSitOffset() const { return SitOffset; }

protected:
	/** Vertical adjustment of the seated character's mesh, in centimeters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seat")
	double SitOffset = 0.0;
};
