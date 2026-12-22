// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "CableComponent.h"
#include "Animation/AnimInstance.h"
#include "BoneControllers/AnimNode_ModifyBone.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Core/MyBondageLifeSeatBase.h"
#include "Core/MyBondageLifeFurnitureBase.h"
#include "Core/MyBondageLifeSkinColorCatalog.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MyBondageLifePlayerController.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "TimerManager.h"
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
	World->InitializeActorsForPlay(FURL());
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

	USceneComponent* ExitPoint = NewObject<USceneComponent>(Furniture, TEXT("ExitPoint"));
	Furniture->AddInstanceComponent(ExitPoint);
	ExitPoint->RegisterComponent();
	ExitPoint->SetWorldLocation(FVector(325.0, -90.0, 20.0));
	ExitPoint->SetWorldRotation(FRotator(0.0, 75.0, 0.0));

	Pawn->ServerTeleportToFurniture_Implementation(FurnitureKey);
	TestEqual(TEXT("Authority connects the cable to the character"), Cable->GetAttachedComponent(),
		static_cast<USceneComponent*>(Pawn->GetMesh()));
	TestTrue(TEXT("The endpoint stays fixed while interacting"), Cable->bAttachEnd);
	TestNotEqual(TEXT("Nearby cable belonging to another piece of furniture is left alone"),
		NeighborCable->GetAttachedComponent(), static_cast<USceneComponent*>(Pawn->GetMesh()));
	Pawn->ServerLeaveFurniture_Implementation(false);
	const FVector ExpectedExit = ExitPoint->GetComponentLocation()
		+ FVector(0.0, 0.0, Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	TestTrue(TEXT("Authority moves the pawn to the named exit even on a forced release"),
		Pawn->GetActorLocation().Equals(ExpectedExit) && Pawn->GetActorRotation().Equals(ExitPoint->GetComponentRotation()));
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

	USceneComponent* StandRoot = NewObject<USceneComponent>(OtherFurniture);
	OtherFurniture->SetRootComponent(StandRoot);
	StandRoot->RegisterComponent();
	const FVector PlacedScale(1.25, 1.0, 0.8);
	OtherFurniture->SetActorScale3D(PlacedScale);
	Pawn->HeightScale = 1.1f;
	Pawn->ApplyHeightScale();
	OtherFurniture->AdaptToOccupant(Pawn);
	TestTrue(TEXT("Scale adaptation is opt-in"), OtherFurniture->GetActorScale3D().Equals(PlacedScale));
	OtherFurniture->ScaleAdapt = true;
	Pawn->ServerTeleportToFurniture_Implementation(OtherFurniture->GetFurnitureKey());
	TestTrue(TEXT("Entry scales from the placed size"), OtherFurniture->GetActorScale3D().Equals(PlacedScale * 1.1, 0.001));
	Pawn->HeightScale = 0.9f;
	Pawn->OnRep_HeightScale();
	TestTrue(TEXT("Changing height does not compound scaling"), OtherFurniture->GetActorScale3D().Equals(PlacedScale * 0.9, 0.001));
	Pawn->ServerLeaveFurniture_Implementation(false);
	TestTrue(TEXT("Exit restores the placed size"), OtherFurniture->GetActorScale3D().Equals(PlacedScale));
	Pawn->HeightScale = 1.0f;
	Pawn->ApplyHeightScale();
	// The shipped red-sole heel has a 9 cm offset. A footwear change must not move the pawn or resize its capsule.
	const FVector BeforeShoes = Pawn->GetActorLocation();
	const double BaseMeshZ = Pawn->GetBaseTranslationOffset().Z;
	const float BaseCapsuleHeight = Pawn->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	USkeletalMesh* BodyAsset = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/Characters/MainCharc/FinalYab/MainCharcF.MainCharcF"));
	if (!TestNotNull(TEXT("Character body mesh"), BodyAsset))
	{
		return false;
	}
	Pawn->GetMesh()->SetSkeletalMeshAsset(BodyAsset);
	UClass* BodyAnimClass = LoadClass<UAnimInstance>(nullptr,
		TEXT("/Game/Characters/MainCharc/FinalYab/Animation/metahuman_base_skel_AnimBlueprint_f.metahuman_base_skel_AnimBlueprint_f_C"));
	if (!TestNotNull(TEXT("Body animation Blueprint"), BodyAnimClass))
	{
		return false;
	}
	Pawn->GetMesh()->SetAnimInstanceClass(BodyAnimClass);
	UAnimInstance* BodyAnim = Pawn->GetMesh()->GetAnimInstance();
	const auto* ButtScale = FindFProperty<FStructProperty>(BodyAnimClass, TEXT("ButtScale"));
	if (!TestNotNull(TEXT("Body animation instance"), BodyAnim) || !TestNotNull(TEXT("ButtScale vector"), ButtScale))
	{
		return false;
	}
	const TPair<int32, double> ButtSizes[] = { {1, 1.0}, {0, 0.1}, {2, 2.0} };
	for (const auto& Size : ButtSizes)
	{
		Pawn->ServerSetButtIndex_Implementation(Size.Key);
		TestTrue(TEXT("Butt size updates the animation vector"),
			ButtScale->ContainerPtrToValuePtr<FVector>(BodyAnim)->Equals(FVector(Size.Value)));
	}
	TSet<FName> ButtBones;
	for (TFieldIterator<FStructProperty> It(BodyAnimClass); It; ++It)
	{
		if (It->Struct == FAnimNode_ModifyBone::StaticStruct())
		{
			const auto* Node = It->ContainerPtrToValuePtr<FAnimNode_ModifyBone>(BodyAnim);
			if (Node->ScaleMode != BMM_Ignore)
			{
				ButtBones.Add(Node->BoneToModify.BoneName);
			}
		}
	}
	TestTrue(TEXT("Animation Blueprint scales both butt bones"), ButtBones.Contains(TEXT("butt_l")) && ButtBones.Contains(TEXT("butt_r")));
	Pawn->SetButtIndex(1);
	const TArray<FMyBondageLifeSkinColorItem>& SkinColors = FMyBondageLifeSkinColorCatalog::GetItems();
	if (!TestTrue(TEXT("Two skin colors are available"), SkinColors.Num() >= 2))
	{
		return false;
	}
	Pawn->SetSkinColorIndex(SkinColors[1].Id);
	Pawn->SetOutfits({10}, {FName(TEXT("1"))});
	USkeletalMeshComponent* Shoes = Pawn->OutfitComponents.FindRef(10);
	if (!TestNotNull(TEXT("High heel component"), Shoes))
	{
		return false;
	}
	const int32 FeetIndex = Shoes->GetMaterialIndex(TEXT("feet"));
	if (!TestTrue(TEXT("High heels have a feet material slot"), FeetIndex != INDEX_NONE))
	{
		return false;
	}
	const auto CheckFeetTexture = [this, Shoes, FeetIndex](const TCHAR* Label, int32 SkinColorId)
	{
		UTexture2D* Expected = FMyBondageLifeSkinColorCatalog::LoadBodyTexture(SkinColorId);
		UTexture* Actual = nullptr;
		UMaterialInterface* Material = Shoes->GetMaterial(FeetIndex);
		TestTrue(Label, Expected && Material &&
			Material->GetTextureParameterValue(FMaterialParameterInfo(TEXT("SkinBase")), Actual) && Actual == Expected);
	};
	CheckFeetTexture(TEXT("Wear high heels after changing skin color"), SkinColors[1].Id);
	Pawn->SetSkinColorIndex(SkinColors[0].Id);
	CheckFeetTexture(TEXT("Change skin color while wearing high heels"), SkinColors[0].Id);
	Pawn->SetOutfits({10, 9, 8}, {FName(TEXT("1")), FName(TEXT("missing_outfit_a")), FName(TEXT("missing_outfit_b"))});
	Shoes = Pawn->OutfitComponents.FindRef(10);
	World->GetTimerManager().Tick(0.6f);
	// Pending timers become eligible on the next frame, even in a synchronous test.
	++GFrameCounter;
	World->GetTimerManager().Tick(0.6f);
	TestTrue(TEXT("Missing outfit rows do not schedule a rebuild of the known outfit"),
		IsValid(Shoes) && Pawn->OutfitComponents.FindRef(10) == Shoes);
	TestEqual(TEXT("Heels raise the network smoothing base"), Pawn->GetBaseTranslationOffset().Z, BaseMeshZ + 9.0);
	TestTrue(TEXT("Heels preserve root position and collision height"), Pawn->GetActorLocation().Equals(BeforeShoes)
		&& FMath::IsNearlyEqual(Pawn->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight(), BaseCapsuleHeight));

	const auto MakeSockSlots = [Pawn](UMaterialInterface* First, UMaterialInterface* Second)
	{
		auto* Mesh = NewObject<USkeletalMesh>(Pawn);
		FSkeletalMaterial Slot1;
		Slot1.MaterialSlotName = TEXT("sock1");
		Slot1.MaterialInterface = First;
		FSkeletalMaterial Slot2;
		Slot2.MaterialSlotName = TEXT("sock2");
		Slot2.MaterialInterface = Second;
		Mesh->SetMaterials({Slot1, Slot2});
		auto* Component = NewObject<USkeletalMeshComponent>(Pawn);
		Component->SetSkeletalMeshAsset(Mesh);
		return Component;
	};
	UMaterialInterface* ShoeOriginal = Shoes->GetMaterial(FeetIndex);
	auto* Sock1 = UMaterialInstanceDynamic::Create(ShoeOriginal, Pawn);
	auto* Sock2 = UMaterialInstanceDynamic::Create(ShoeOriginal, Pawn);
	auto* TestSocks = MakeSockSlots(Sock1, Sock2);
	auto* TestShoes = MakeSockSlots(ShoeOriginal, ShoeOriginal);
	Pawn->OutfitComponents.Add(9, TestSocks);
	Pawn->OutfitComponents.Add(10, TestShoes);
	Pawn->OutfitBaseMaterials.Add(TestSocks, {Sock1, Sock2});
	UMaterialInterface* HiddenMaterial = Pawn->HiddenBodyMaterial.Get();
	if (!TestNotNull(TEXT("Hidden material for socks"), HiddenMaterial))
	{
		return false;
	}
	TestSocks->SetMaterial(0, HiddenMaterial);
	Pawn->ApplyOutfitColors();
	TestTrue(TEXT("Only a hidden sock slot supplies its own material to the shoe"),
		TestShoes->GetMaterial(0) == Sock1 && TestShoes->GetMaterial(1) == ShoeOriginal);
	TestSocks->SetMaterial(1, HiddenMaterial);
	Pawn->ApplyOutfitColors();
	TestTrue(TEXT("Both hidden sock slots map to their matching shoe slots"),
		TestShoes->GetMaterial(0) == Sock1 && TestShoes->GetMaterial(1) == Sock2);
	Pawn->OutfitComponents.Remove(9);
	Pawn->ApplyOutfitColors();
	TestTrue(TEXT("Removing socks restores the shoe materials"),
		TestShoes->GetMaterial(0) == ShoeOriginal && TestShoes->GetMaterial(1) == ShoeOriginal);
	Pawn->OutfitBaseMaterials.Remove(TestSocks);
	Pawn->OutfitComponents.Add(10, Shoes);

	UClass* SeatClass = LoadClass<AMyBondageLifeSeatBase>(nullptr,
		TEXT("/Game/FunctionActor_BP/Actor_InteractiveFurniture.Actor_InteractiveFurniture_C"));
	if (!TestNotNull(TEXT("Seat Blueprint"), SeatClass))
	{
		return false;
	}
	AMyBondageLifeSeatBase* Seat = World->SpawnActor<AMyBondageLifeSeatBase>(SeatClass,
		FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("Seat"), Seat))
	{
		return false;
	}
	USceneComponent* SitPoint = NewObject<USceneComponent>(Seat, TEXT("SitPoint_77"));
	Seat->AddInstanceComponent(SitPoint);
	SitPoint->RegisterComponent();
	SitPoint->SetWorldLocation(BeforeShoes);
	Pawn->ServerSitOnSeat_Implementation(Seat);
	TestTrue(TEXT("Sitting overrides footwear lift"), Pawn->IsSitting()
		&& FMath::IsNearlyEqual(Pawn->GetBaseTranslationOffset().Z, BaseMeshZ + Seat->GetSitOffset()));
	Pawn->ServerStandUp_Implementation();
	TestEqual(TEXT("Standing restores footwear lift"), Pawn->GetBaseTranslationOffset().Z, BaseMeshZ + 9.0);

	// A sitting snapshot should update the mesh but leave remote capsule placement to movement replication.
	const FVector ReplicaLocation = Pawn->GetActorLocation();
	Pawn->SetRole(ROLE_SimulatedProxy);
	if (FBoolProperty* Sitting = FindFProperty<FBoolProperty>(Pawn->GetClass(), TEXT("bSitting")))
	{
		Sitting->SetPropertyValue_InContainer(Pawn, true);
		Pawn->ProcessEvent(Pawn->FindFunction(TEXT("OnRep_Sitting")), nullptr);
		TestTrue(TEXT("Replica sit notification does not teleport the capsule"), Pawn->GetActorLocation().Equals(ReplicaLocation));
	}
	Pawn->SetActorLocation(ReplicaLocation + FVector(0.0, 0.0, 90.0));
	Pawn->PlacementSnapshotLocation = FRepMovement::RebaseOntoZeroOrigin(ReplicaLocation, Pawn);
	Pawn->PlacementSnapshotMode = 2;
	Pawn->PlacementSnapshotSerial = 1;
	Pawn->OnRep_PlacementSnapshot();
	TestTrue(TEXT("An authoritative fixed-pose snapshot repairs a floating replica"),
		Pawn->GetActorLocation().Equals(ReplicaLocation));
	Pawn->SetActorLocation(ReplicaLocation + FVector(0.0, 0.0, 90.0));
	Pawn->PlacementSnapshotMode = 0;
	Pawn->PlacementSnapshotSerial = 2;
	Pawn->OnRep_PlacementSnapshot();
	TestTrue(TEXT("A moving replica is not snapped by a placement snapshot"),
		Pawn->GetActorLocation().Equals(ReplicaLocation + FVector(0.0, 0.0, 90.0)));
	Pawn->SetRole(ROLE_Authority);

	AMyBondageLifeCharacter* Leader = World->SpawnActor<AMyBondageLifeCharacter>(CharacterClass, FVector(500, 0, 150), FRotator::ZeroRotator, Params);
	AMyBondageLifeCharacter* SecondFollower = World->SpawnActor<AMyBondageLifeCharacter>(CharacterClass, FVector(500, 180, 150), FRotator::ZeroRotator, Params);
	UClass* ControllerClass = LoadClass<AMyBondageLifePlayerController>(nullptr,
		TEXT("/Game/ThirdPerson/Blueprints/BP_ThirdPersonPlayerController.BP_ThirdPersonPlayerController_C"));
	if (!TestNotNull(TEXT("Room controller Blueprint"), ControllerClass))
	{
		return false;
	}
	AMyBondageLifePlayerController* Observer = World->SpawnActor<AMyBondageLifePlayerController>(ControllerClass);
	if (!TestNotNull(TEXT("Traction leader"), Leader) || !TestNotNull(TEXT("Second follower"), SecondFollower)
		|| !TestNotNull(TEXT("Traction observer"), Observer))
	{
		return false;
	}

	Observer->SetAsLocalPlayerController();
	Leader->SetAccountNameFree(TEXT("leader"));
	Pawn->SetAccountNameFree(TEXT("follower_one"));
	SecondFollower->SetAccountNameFree(TEXT("follower_two"));
	Pawn->ServerSetTractionLeaderAccount_Implementation(TEXT("leader"));
	SecondFollower->ServerSetTractionLeaderAccount_Implementation(TEXT("leader"));
	Observer->UpdateTractionChains(1.0f);
	TestEqual(TEXT("Observer builds one cable for each follower"), Observer->TractionCables.Num(), 2);
	for (const auto& Entry : Observer->TractionCables)
	{
		const AActor* CableActor = Entry.Value.Actor.Get();
		TestTrue(TEXT("Each visual uses the same leader without spawning an extra replicated actor"),
			Entry.Value.Leader.Get() == Leader && CableActor && !CableActor->GetIsReplicated());
	}
	SecondFollower->ServerSetTractionLeaderAccount_Implementation(FString());
	Observer->UpdateTractionChains(1.0f);
	TestEqual(TEXT("Releasing one follower preserves the other cable"), Observer->TractionCables.Num(), 1);
	TestTrue(TEXT("The remaining link belongs to the first follower"), Observer->TractionCables.Contains(Pawn));
	Observer->ClearTractionChains();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMyBondageLifeLedgeSupportTest, "MyBondageLife.Movement.LedgeSupport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMyBondageLifeLedgeSupportTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	AActor* Platform = World->SpawnActor<AActor>();
	UBoxComponent* Surface = NewObject<UBoxComponent>(Platform);
	Platform->SetRootComponent(Surface);
	Platform->AddInstanceComponent(Surface);
	Surface->SetBoxExtent(FVector(100.0, 100.0, 20.0));
	Surface->SetCollisionProfileName(TEXT("BlockAll"));
	Surface->RegisterComponent();

	UClass* CharacterClass = LoadClass<AMyBondageLifeCharacter>(nullptr,
		TEXT("/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter.BP_ThirdPersonCharacter_C"));
	if (!TestNotNull(TEXT("Character Blueprint"), CharacterClass))
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Pawn = World->SpawnActor<AMyBondageLifeCharacter>(CharacterClass, FVector(0, 0, 300), FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("Character"), Pawn))
	{
		return false;
	}

	auto* Movement = Pawn->GetCharacterMovement();
	const auto* Capsule = Pawn->GetCapsuleComponent();
	const double StandingZ = Surface->GetScaledBoxExtent().Z + Capsule->GetScaledCapsuleHalfHeight() + 2.0;
	const FVector Center(0, 0, StandingZ);
	const FVector Edge(100.0 + Capsule->GetScaledCapsuleRadius() * 0.45, 0, StandingZ);
	Movement->bRunPhysicsWithNoController = true;

	FFindFloorResult Floor;
	Pawn->SetActorLocation(Center, false, nullptr, ETeleportType::TeleportPhysics);
	Movement->SetMovementMode(MOVE_Walking);
	Movement->FindFloor(Center, Floor, false);
	TestTrue(TEXT("The middle of the platform supports the character"), Floor.IsWalkableFloor());

	Pawn->SetActorLocation(Edge, false, nullptr, ETeleportType::TeleportPhysics);
	Movement->FindFloor(Edge, Floor, false);
	TestFalse(TEXT("Contact limited to the outside of the capsule does not count as floor"), Floor.IsWalkableFloor());
	Pawn->ReleaseUnsupportedIdleLedge(0.025f);
	TestTrue(TEXT("Idle ledge detection enters falling mode"), Movement->IsFalling());
	for (int32 Step = 0; Step < 20; ++Step)
	{
		Movement->TickComponent(0.025f, LEVELTICK_All, &Movement->PrimaryComponentTick);
	}
	TestTrue(TEXT("With no input, the character falls below the edge"), Pawn->GetActorLocation().Z < StandingZ - 5.0);
	return true;
}

#endif
