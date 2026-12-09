// Fill out your copyright notice in the Description page of Project Settings.

#include "ClassFeatureEditorModule.h"

#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "Engine/World.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HttpManager.h"
#include "HttpModule.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreAsyncTaskNotificationImpl.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "RecipeIngredientCustomization.h"

IMPLEMENT_MODULE(FClassFeatureEditorModule, ClassFeatureEditor)

namespace
{
	const FName CoreTaskNotificationFactoryName(TEXT("ArtisticSWCoreTaskNotifications"));

	bool HasNetworkedPIEWorld()
	{
		if (GEditor)
		{
			for (const FWorldContext& Context : GEditor->GetWorldContexts())
			{
				if (const UWorld* World = Context.World(); Context.WorldType == EWorldType::PIE
					&& World && World->GetNetMode() != NM_Standalone)
				{
					return true;
				}
			}
		}
		return false;
	}

	void DrainEditorHttpRequests()
	{
		FHttpModule* Http = FModuleManager::GetModulePtr<FHttpModule>(TEXT("HTTP"));
		if (!Http)
		{
			return;
		}

		// App pre-exit follows engine analytics and Slate teardown. Let the
		// running HTTP worker finish while the game thread delivers completions.
		// The engine's regular shutdown handles anything still pending at the deadline.
		constexpr double DrainBudgetSeconds = 2.0;
		constexpr float PollIntervalSeconds = 0.05f;
		FHttpManager& Manager = Http->GetHttpManager();
		double LastTick = FPlatformTime::Seconds();
		const double Deadline = LastTick + DrainBudgetSeconds;
		bool bWasIdle = false;
		do
		{
			FPlatformProcess::Sleep(PollIntervalSeconds);
			const double Now = FPlatformTime::Seconds();
			Manager.FlushTick(static_cast<float>(Now - LastTick));
			LastTick = Now;

			const FHttpStats Stats = Manager.GetHttpStats();
			const bool bIdle = Stats.RequestsInQueue.load() == 0 && Stats.RequestsInFlight.load() == 0;
			if (bIdle && bWasIdle)
			{
				break;
			}
			bWasIdle = bIdle;
		} while (LastTick < Deadline);
	}

#if WITH_DEV_AUTOMATION_TESTS
	TOptional<FInternationalization::FCultureStateSnapshot> StartupSmokeCulture;
	int32 StartupSmokeTestsRemaining = 0;
	bool bStartupSmokeWindowOpen = false;

	void RestoreSmokeTestCulture()
	{
		if (StartupSmokeCulture.IsSet())
		{
			FInternationalization::Get().RestoreCultureState(StartupSmokeCulture.GetValue());
			StartupSmokeCulture.Reset();
		}
		StartupSmokeTestsRemaining = 0;
		bStartupSmokeWindowOpen = false;
	}

	void SetSmokeTestCulture(FAutomationTestBase* Test)
	{
		if (!bStartupSmokeWindowOpen || StartupSmokeCulture.IsSet()
			|| !EnumHasAnyFlags(Test->GetTestFlags(), EAutomationTestFlags::SmokeFilter))
		{
			return;
		}

		// The startup suite contains source-language formatting assertions in UE 5.8.
		// Set its fixture culture once to avoid reloading editor translations per test.
		TArray<FAutomationTestInfo> Tests;
		FAutomationTestFramework::Get().GetValidTestNames(Tests);
		for (const FAutomationTestInfo& Info : Tests)
		{
			if (EnumHasAnyFlags(Info.GetTestFlags(), EAutomationTestFlags::SmokeFilter))
			{
				++StartupSmokeTestsRemaining;
			}
		}
		FInternationalization& Internationalization = FInternationalization::Get();
		Internationalization.BackupCultureState(StartupSmokeCulture.Emplace());
		Internationalization.SetCurrentLanguageAndLocale(Internationalization.GetInvariantCulture()->GetName());
	}

	void FinishStartupSmokeTest(FAutomationTestBase* Test)
	{
		if (StartupSmokeTestsRemaining > 0
			&& EnumHasAnyFlags(Test->GetTestFlags(), EAutomationTestFlags::SmokeFilter)
			&& --StartupSmokeTestsRemaining == 0)
		{
			RestoreSmokeTestCulture();
		}
	}
#endif
}

void FClassFeatureEditorModule::StartupModule()
{
	PIEThrottleSetupHandle = FCoreDelegates::GetOnPostEngineInit().AddLambda([this]
	{
		if (GEditor)
		{
			auto Delegate = UEditorEngine::FShouldDisableCPUThrottling::CreateStatic(&HasNetworkedPIEWorld);
			PIEThrottleHandle = Delegate.GetHandle();
			GEditor->ShouldDisableCPUThrottlingDelegates.Add(MoveTemp(Delegate));
		}
	});
	if (!IsRunningCommandlet())
	{
		HttpPreExitHandle = FCoreDelegates::OnPreExit.AddStatic(&DrainEditorHttpRequests);
	}
#if WITH_DEV_AUTOMATION_TESTS
	FAutomationTestFramework& Automation = FAutomationTestFramework::Get();
	bStartupSmokeWindowOpen = true;
	SmokeTestStartHandle = Automation.OnTestStartEvent.AddStatic(&SetSmokeTestCulture);
	SmokeTestEndHandle = Automation.OnTestEndEvent.AddStatic(&FinishStartupSmokeTest);
	SmokeTestStartupCompleteHandle = FCoreDelegates::GetOnPostEngineInit().AddStatic(&RestoreSmokeTestCulture);
#endif
	if (FApp::IsUnattended() || FParse::Param(FCommandLine::Get(), TEXT("SWCoreTaskNotifications")))
	{
		// UE 5.8 can release a queued Slate task notification after ICU teardown.
		// Use the engine's log-backed notifications when the editor is run for automation.
		FAsyncTaskNotificationFactory::Get().RegisterFactory(CoreTaskNotificationFactoryName,
			[]() -> FAsyncTaskNotificationFactory::FImplPointerType
			{
				return MakeShared<FCoreAsyncTaskNotificationImpl>();
			});
		bRegisteredCoreTaskNotificationFactory = true;
	}

	FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	PropertyEditor.RegisterCustomPropertyTypeLayout(TEXT("CraftingItemStack"),
		FOnGetPropertyTypeCustomizationInstance::CreateStatic(&FRecipeIngredientCustomization::MakeInstance));
}

void FClassFeatureEditorModule::ShutdownModule()
{
	FCoreDelegates::GetOnPostEngineInit().Remove(PIEThrottleSetupHandle);
	if (GEditor && PIEThrottleHandle.IsValid())
	{
		GEditor->ShouldDisableCPUThrottlingDelegates.RemoveAll([this](const auto& Delegate)
		{
			return Delegate.GetHandle() == PIEThrottleHandle;
		});
	}
	FCoreDelegates::OnPreExit.Remove(HttpPreExitHandle);
#if WITH_DEV_AUTOMATION_TESTS
	FAutomationTestFramework& Automation = FAutomationTestFramework::Get();
	Automation.OnTestStartEvent.Remove(SmokeTestStartHandle);
	Automation.OnTestEndEvent.Remove(SmokeTestEndHandle);
	FCoreDelegates::GetOnPostEngineInit().Remove(SmokeTestStartupCompleteHandle);
	RestoreSmokeTestCulture();
#endif
	if (FModuleManager::Get().IsModuleLoaded(TEXT("PropertyEditor")))
	{
		FModuleManager::GetModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"))
			.UnregisterCustomPropertyTypeLayout(TEXT("CraftingItemStack"));
	}

	if (bRegisteredCoreTaskNotificationFactory)
	{
		FAsyncTaskNotificationFactory::Get().UnregisterFactory(CoreTaskNotificationFactoryName);
		bRegisteredCoreTaskNotificationFactory = false;
	}
}
