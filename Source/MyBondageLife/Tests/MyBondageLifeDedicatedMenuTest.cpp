// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Core/MyBondageLifeEOSSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Network/MyBondageLifeRoomSubsystem.h"
#include "UI/MainSceneWidget.h"
#include "UObject/UObjectIterator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMyBondageLifeDedicatedMenuTest, "MyBondageLife.DedicatedRooms.LocalMenuJoin",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
	UButton* FindMenuButton(UMainSceneWidget& Menu, const TCHAR* Text)
	{
		UButton* Found = nullptr;
		Menu.WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			if (auto* Button = Cast<UButton>(Widget))
			{
				if (const auto* Label = Cast<UTextBlock>(Button->GetContent());
					Label && Label->GetText().ToString() == Text)
				{
					Found = Button;
				}
			}
		});
		return Found;
	}

	class FJoinDedicatedRoomFromMenu : public IAutomationLatentCommand
	{
	public:
		explicit FJoinDedicatedRoomFromMenu(FAutomationTestBase& InTest)
			: Test(InTest)
		{
		}

		bool Update() override
		{
			if (FPlatformTime::Seconds() >= Deadline)
			{
				Test.AddError(FString::Printf(TEXT("Local dedicated menu join timed out at step %d"), Step));
				return true;
			}
			UWorld* World = nullptr;
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (Context.WorldType == EWorldType::Game)
				{
					World = Context.World();
					break;
				}
			}
			if (!World || !World->HasBegunPlay() || !World->GetGameInstance()) { return false; }
			if (Step == 0)
			{
				auto* Account = World->GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>();
				Account->RequestLogin(FPlatformMisc::GetEnvironmentVariable(TEXT("MBL_TEST_ACCOUNT")),
					FPlatformMisc::GetEnvironmentVariable(TEXT("MBL_TEST_PASSWORD")));
				++Step;
				return false;
			}
			if (Step == 3)
			{
				const auto* Session = World->GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>();
				const auto* Controller = World->GetGameInstance()->GetFirstLocalPlayerController();
				const auto* Driver = World->GetNetDriver();
				const auto* Connection = Driver ? Driver->ServerConnection.Get() : nullptr;
				if (World->GetNetMode() == NM_Client && !GEngine->PendingNetGameFromWorld(World)
					&& Connection && Connection->GetConnectionState() == USOCK_Open
					&& Controller && Connection->PlayerController == Controller && Controller->GetPawn())
				{
					Test.TestTrue(TEXT("Bound owner retains the settings entry"), Session->IsDedicatedRoomOwner());
					++Step;
					World->GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>()->LeaveRoom();
				}
				return false;
			}
			if (Step >= 4 && Step != 6 && World->GetNetMode() != NM_Standalone)
			{
				return false;
			}
			if (Step == 6)
			{
				if (*TransitionVerified) { return true; }
				const double Now = FPlatformTime::Seconds();
				if (Now >= NextStatusCheck)
				{
					NextStatusCheck = Now + 2.0;
					World->GetGameInstance()->GetSubsystem<UMyBondageLifeRoomSubsystem>()->RequestDedicated(
						TEXT("mine"), TEXT("GET"), nullptr,
						[Verified = TransitionVerified, bCheckEos = bSwitchToEos](const FText& Error, const TSharedPtr<FJsonObject>& Result)
						{
							FString Mode;
							if (Error.IsEmpty() && Result && Result->TryGetStringField(TEXT("hostingMode"), Mode)
								&& Mode == (bCheckEos ? TEXT("eos") : TEXT("closed")))
							{
								*Verified = true;
							}
						});
				}
				return false;
			}
			for (TObjectIterator<UMainSceneWidget> It; It; ++It)
			{
				if (It->GetWorld() != World || !It->IsInViewport() || !It->WidgetTree) { continue; }
				const TCHAR* Label = Step == 1 ? TEXT("创建房间") : Step == 2 ? TEXT("进入自建服务器房间")
					: Step == 4 ? (bSwitchToEos ? TEXT("创建房间") : TEXT("我的服务器"))
					: Step == 5 ? (bSwitchToEos ? TEXT("创建普通 EOS 房间") : TEXT("关闭服务器房间")) : nullptr;
				if (Step == 7)
				{
					const auto* EOS = World->GetGameInstance()->GetSubsystem<UMyBondageLifeEOSSubsystem>();
					if (FPlatformTime::Seconds() >= EosConfirmAt && EOS && EOS->IsLoggedIn())
					{
						if (auto* RoomInfo = FindRoomInfo(World))
						{
							if (auto* Confirm = Cast<UButton>(RoomInfo->WidgetTree->FindWidget(TEXT("W_Confirm"))))
							{
								Step = 6;
								Confirm->OnClicked.Broadcast();
							}
						}
					}
					break;
				}
				if (!Label) { continue; }
				UButton* Button = FindMenuButton(**It, Label);
				if (Button && Button->GetIsEnabled() && Button->IsVisible())
				{
					Test.AddInfo(FString::Printf(TEXT("Activating menu control at step %d"), Step));
					++Step;
					Button->OnClicked.Broadcast();
					if (Step == 6 && bSwitchToEos)
					{
						Step = 7;
						EosConfirmAt = FPlatformTime::Seconds() + 1.0;
					}
					break;
				}
			}
			return false;
		}

	private:
		static UUserWidget* FindRoomInfo(UWorld* World)
		{
			for (TObjectIterator<UUserWidget> It; It; ++It)
			{
				if (It->GetWorld() == World && It->IsInViewport() && It->IsVisible() && It->WidgetTree
					&& It->GetClass()->GetName() == TEXT("WBP_RoomInfo_C"))
				{
					return *It;
				}
			}
			return nullptr;
		}

		FAutomationTestBase& Test;
		const double Deadline = FPlatformTime::Seconds() + 110.0;
		int32 Step = 0;
		double NextStatusCheck = 0.0;
		double EosConfirmAt = 0.0;
		const bool bSwitchToEos = FParse::Param(FCommandLine::Get(), TEXT("MBLTestSwitchToEos"));
		TSharedRef<bool> TransitionVerified = MakeShared<bool>(false);
	};
}

bool FMyBondageLifeDedicatedMenuTest::RunTest(const FString&)
{
	if (!UMyBondageLifeRoomSubsystem::IsDedicatedPreviewEnabled())
	{
		AddInfo(TEXT("Skipped: this test runs only with the local dedicated-room API enabled."));
		return true;
	}
	if (FPlatformMisc::GetEnvironmentVariable(TEXT("MBL_TEST_ACCOUNT")).IsEmpty()
		|| FPlatformMisc::GetEnvironmentVariable(TEXT("MBL_TEST_PASSWORD")).IsEmpty())
	{
		AddError(TEXT("This test requires a local preview API and a paired disposable test account."));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FJoinDedicatedRoomFromMenu(*this));
	return true;
}

#endif
