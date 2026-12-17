#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MyBondageLifeRoomLightActor.generated.h"

/** Local interaction point for the room's lighting controls. */
UCLASS(Blueprintable)
class MYBONDAGELIFE_API AMyBondageLifeRoomLightActor : public AActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Room Lighting", meta = (ClampMin = "0"))
	float InteractionRange = 250.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Room Lighting")
	TObjectPtr<USceneComponent> InteractionPointOverride;

	FVector GetInteractionLocation() const;
};
