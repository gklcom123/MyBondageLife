// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Core/MyBondageLifeSeatBase.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "MyBondageLifeCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMyBondageLifeSeatOccupancyTest, "MyBondageLife.Seating.MultiSeatOccupancy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMyBondageLifeSeatOccupancyTest::RunTest(const FString& Parameters)
{
	UClass* SeatClass = LoadClass<AMyBondageLifeSeatBase>(nullptr,
		TEXT("/Game/FunctionActor_BP/Actor_InteractiveFurniture.Actor_InteractiveFurniture_C"));
	UClass* CharacterClass = LoadClass<AMyBondageLifeCharacter>(nullptr,
		TEXT("/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter.BP_ThirdPersonCharacter_C"));
	if (!TestNotNull(TEXT("Seat Blueprint"), SeatClass) || !TestNotNull(TEXT("Character Blueprint"), CharacterClass))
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

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMyBondageLifeSeatBase* Seat = World->SpawnActor<AMyBondageLifeSeatBase>(
		SeatClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (!TestNotNull(TEXT("Seat actor"), Seat))
	{
		return false;
	}
	TestEqual(TEXT("The original Blueprint has one legacy seat"), Seat->GetSitPoints().Num(), 1);

	const auto AddSitPoint = [Seat](FName Name, double X, double Yaw = 0.0)
	{
		USceneComponent* Component = NewObject<USceneComponent>(Seat, Name);
		Seat->AddInstanceComponent(Component);
		Component->SetupAttachment(Seat->GetRootComponent());
		Component->SetRelativeLocation(FVector(X, 0.0, 45.0));
		Component->SetRelativeRotation(FRotator(0.0, Yaw, 0.0));
		Component->RegisterComponent();
	};
	const FRotator FirstSeatRotation(0.0, 110.0, 0.0);
	const FRotator SecondSeatRotation(0.0, -40.0, 0.0);
	AddSitPoint(TEXT("SitPoint_0"), 0.0, SecondSeatRotation.Yaw);
	AddSitPoint(TEXT("SitPoint_1"), 75.0, FirstSeatRotation.Yaw);
	AddSitPoint(TEXT("SitPoint_Marker"), 0.0);
	TestEqual(TEXT("Two numbered points replace the legacy point"), Seat->GetSitPoints().Num(), 2);

	const auto SpawnCharacter = [World, CharacterClass, &SpawnParams](double X)
	{
		return World->SpawnActor<AMyBondageLifeCharacter>(
			CharacterClass, FVector(X, 0.0, 90.0), FRotator::ZeroRotator, SpawnParams);
	};
	AMyBondageLifeCharacter* First = SpawnCharacter(75.0);
	AMyBondageLifeCharacter* Second = SpawnCharacter(60.0);
	AMyBondageLifeCharacter* Third = SpawnCharacter(20.0);
	AMyBondageLifeCharacter* FarAway = SpawnCharacter(500.0);
	if (!TestNotNull(TEXT("First player"), First) || !TestNotNull(TEXT("Second player"), Second)
		|| !TestNotNull(TEXT("Third player"), Third) || !TestNotNull(TEXT("Distant player"), FarAway))
	{
		return false;
	}

	double MaxDistanceSquared = AMyBondageLifeSeatBase::InteractionDistanceSquared;
	if (!TestNotNull(FString::Printf(TEXT("First player has an available point at %s"),
		*First->GetActorLocation().ToString()), Seat->FindClosestAvailableSitPoint(*First, MaxDistanceSquared)))
	{
		for (const USceneComponent* Point : Seat->GetSitPoints())
		{
			AddInfo(FString::Printf(TEXT("%s at %s"), *Point->GetName(), *Point->GetComponentLocation().ToString()));
		}
		return false;
	}

	const ENetworkSmoothingMode WalkingSmoothing = Second->GetCharacterMovement()->NetworkSmoothingMode;
	First->ServerSitOnSeat_Implementation(Seat);
	Second->ServerSitOnSeat_Implementation(Seat);
	Third->ServerSitOnSeat_Implementation(Seat);
	TestEqual(TEXT("The first player gets the closer numbered point"), First->GetOccupiedSeatPoint(), FName(TEXT("SitPoint_1")));
	TestEqual(TEXT("A same-frame claimant gets the other free point"), Second->GetOccupiedSeatPoint(), FName(TEXT("SitPoint_0")));
	TestFalse(TEXT("A third player cannot sit when both points are occupied"), Third->IsSitting());
	TestTrue(TEXT("Each player faces the selected seat point"),
		First->GetActorRotation().Equals(FirstSeatRotation) && Second->GetActorRotation().Equals(SecondSeatRotation));
	First->SetActorRotation(FRotator::ZeroRotator);
	static_cast<ACharacter*>(First)->OnRep_ReplicatedMovement();
	TestTrue(TEXT("A late movement update cannot leave the character facing the walking direction"),
		First->GetActorRotation().Equals(FirstSeatRotation));

	USpringArmComponent* Boom = First->GetCameraBoom();
	AActor* Wall = World->SpawnActor<AActor>();
	UBoxComponent* WallBox = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(WallBox);
	WallBox->InitBoxExtent(FVector(5.0, 200.0, 200.0));
	WallBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	WallBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	WallBox->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
	const FVector ArmOrigin = Boom->GetComponentLocation() + Boom->TargetOffset;
	const FRotator ViewRotation = Boom->GetTargetRotation();
	WallBox->SetWorldLocationAndRotation(ArmOrigin - ViewRotation.Vector() * 120.0, ViewRotation);
	WallBox->RegisterComponent();
	Boom->TickComponent(1.0f / 60.0f, LEVELTICK_All, &Boom->PrimaryComponentTick);
	const FVector CameraPosition = Boom->GetSocketLocation(USpringArmComponent::SocketName);
	TestTrue(TEXT("The seated camera retracts in front of the wall"),
		Boom->IsCollisionFixApplied() && FVector::Dist(ArmOrigin, CameraPosition) < 115.0);
	Wall->Destroy();

	USceneComponent* BlueprintExit = Seat->FindExitPoint();
	const FName ExitName = BlueprintExit ? BlueprintExit->GetFName() : NAME_None;
	if (BlueprintExit) { BlueprintExit->Rename(TEXT("DisabledExitPointForTest")); }
	const FVector LegacyExit = Second->GetActorLocation();
	Second->ServerStandUp_Implementation();
	TestEqual(TEXT("A chair with no ExitPoint preserves the original exit position"), Second->GetActorLocation(), LegacyExit);
	TestTrue(TEXT("Standing up restores the previous network smoothing mode"),
		Second->GetCharacterMovement()->NetworkSmoothingMode == WalkingSmoothing);
	if (BlueprintExit) { BlueprintExit->Rename(*ExitName.ToString()); }
	Third->ServerSitOnSeat_Implementation(Seat);
	TestEqual(TEXT("Standing up releases only the vacated point"), Third->GetOccupiedSeatPoint(), FName(TEXT("SitPoint_0")));
	TestEqual(TEXT("The other occupant still has their original point"), First->GetOccupiedSeatPoint(), FName(TEXT("SitPoint_1")));

	First->Destroy();
	FarAway->ServerSitOnSeat_Implementation(Seat);
	TestFalse(TEXT("An out-of-range request cannot claim an open point"), FarAway->IsSitting());
	FarAway->SetActorLocation(FVector(75.0, 0.0, 90.0));
	FarAway->ServerSitOnSeat_Implementation(Seat);
	TestEqual(TEXT("Removing a seated character frees their point"), FarAway->GetOccupiedSeatPoint(), FName(TEXT("SitPoint_1")));

	if (!BlueprintExit) { AddSitPoint(TEXT("ExitPoint"), 210.0); }
	const USceneComponent* ExitPoint = Seat->FindExitPoint();
	if (!TestNotNull(TEXT("Configured ExitPoint"), ExitPoint)) { return false; }
	const FVector ExpectedExit = ExitPoint->GetComponentLocation() +
		FVector(0, 0, FarAway->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FarAway->ServerStandUp_Implementation();
	TestEqual(TEXT("Standing up puts the character's feet at ExitPoint"), FarAway->GetActorLocation(), ExpectedExit);
	TestTrue(TEXT("The other seat remains occupied"), Third->IsSitting());
	return true;
}

#endif
