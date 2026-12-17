#include "Core/MyBondageLifeRoomLightActor.h"

#include "Components/SceneComponent.h"

FVector AMyBondageLifeRoomLightActor::GetInteractionLocation() const
{
	return InteractionPointOverride ? InteractionPointOverride->GetComponentLocation() : GetActorLocation();
}
