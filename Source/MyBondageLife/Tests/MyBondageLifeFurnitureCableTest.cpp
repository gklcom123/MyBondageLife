// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "CableComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/MyBondageLifeFurnitureBase.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "MyBondageLifeCharacter.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMyBondageLifeFurnitureCableTest, "MyBondageLife.Furniture.HangingCableReplication",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMyBondageLifeFurnitureCableTest::RunTest(const FString& Parameters)
{
	UClass* CableClass = LoadClass<AActor>(nullptr,
		TEXT("/Game/FunctionActor_BP/Chain/Actor_HangingCable.Actor_HangingCable_C"));
	UClass* CharacterClass = LoadClass<AMyBondageLifeCharacter>(nullptr,
		TEXT("/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter.BP_ThirdPersonCharacter_C"));
	if (!TestNotNull(TEXT("Hanging cable Blueprint"), CableClass) || !TestNotNull(TEXT("Character Blueprint"), CharacterClass))
	{
		return false;
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMyBondageLifeFurnitureBase* Furniture = World->SpawnActor<AMyBondageLifeFurnitureBase>();
	AMyBondageLifeFurnitureBase* OtherFurniture = World->SpawnActor<AMyBondageLifeFurnitureBase>();
	AMyBondageLifeCharacter* Pawn = World->SpawnActor<AMyBondageLifeCharacter>(
		CharacterClass, FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("Furniture"), Furniture) || !TestNotNull(TEXT("Other furniture"), OtherFurniture)
		|| !TestNotNull(TEXT("Character replica"), Pawn))
	{
		return false;
	}

	Furniture->FurnitureId = TEXT("test_hanging");
	const auto SpawnCable = [World, CableClass, Params](AActor* FurnitureOwner)
	{
		FActorSpawnParameters CableParams = Params;
		CableParams.Owner = FurnitureOwner;
		AActor* Actor = World->SpawnActor<AActor>(CableClass, FVector::ZeroVector, FRotator::ZeroRotator, CableParams);
		return Actor ? Actor->FindComponentByClass<UCableComponent>() : nullptr;
	};
	UCableComponent* Cable = SpawnCable(Furniture);
	UCableComponent* NeighborCable = SpawnCable(OtherFurniture);
	if (!TestNotNull(TEXT("Hanging cable component"), Cable)
		|| !TestNotNull(TEXT("Nearby cable on different furniture"), NeighborCable))
	{
		return false;
	}

	const FVector RestOffset(1.0, 2.0, 3.0);
	Cable->EndLocation = RestOffset;
	Cable->bAttachEnd = false;
	const USceneComponent* RestTarget = Cable->GetAttachedComponent();
	const FName RestSocket = Cable->AttachEndToSocketName;
	const FString FurnitureKey = Furniture->GetFurnitureKey();

	Pawn->ServerTeleportToFurniture_Implementation(FVector::ZeroVector, FRotator::ZeroRotator, FurnitureKey);
	TestEqual(TEXT("Authority connects the cable to the character"), Cable->GetAttachedComponent(),
		static_cast<USceneComponent*>(Pawn->GetMesh()));
	TestTrue(TEXT("The endpoint stays fixed while interacting"), Cable->bAttachEnd);
	TestNotEqual(TEXT("Nearby cable belonging to another piece of furniture is left alone"),
		NeighborCable->GetAttachedComponent(), static_cast<USceneComponent*>(Pawn->GetMesh()));
	Pawn->ServerLeaveFurniture_Implementation();
	TestTrue(TEXT("Leaving restores the original endpoint settings"),
		Cable->EndLocation == RestOffset && !Cable->bAttachEnd
		&& Cable->GetAttachedComponent() == RestTarget && Cable->AttachEndToSocketName == RestSocket);

	FStrProperty* KeyProperty = FindFProperty<FStrProperty>(Pawn->GetClass(), TEXT("HangingCableFurnitureKey"));
	if (!TestNotNull(TEXT("Furniture key is reflected"), KeyProperty))
	{
		return false;
	}
	TestTrue(TEXT("Furniture key is a replicated property with a notify"), KeyProperty->HasAllPropertyFlags(CPF_Net | CPF_RepNotify));
	UFunction* OnRep = Pawn->FindFunction(KeyProperty->RepNotifyFunc);
	if (!TestNotNull(TEXT("Replication callback"), OnRep))
	{
		return false;
	}

	// Rebuild the effect from the initial snapshot alone, just like a late observer
	// receiving the character for the first time without the owner's controller.
	const FEditorScriptExecutionGuard ScriptGuard;
	TestNull(TEXT("Replica does not have a player controller"), Pawn->GetController());
	KeyProperty->SetPropertyValue_InContainer(Pawn, FurnitureKey);
	Pawn->ProcessEvent(OnRep, nullptr);
	TestEqual(TEXT("An observer links the cable from the replicated key"), Cable->GetAttachedComponent(),
		static_cast<USceneComponent*>(Pawn->GetMesh()));
	KeyProperty->SetPropertyValue_InContainer(Pawn, FString());
	Pawn->ProcessEvent(OnRep, nullptr);
	TestTrue(TEXT("An observer also restores the cable"), Cable->EndLocation == RestOffset && !Cable->bAttachEnd);
	return true;
}

#endif
