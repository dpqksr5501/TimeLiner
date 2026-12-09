// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "Delegates/IDelegateInstance.h"
#include "Modules/ModuleManager.h"

class FClassFeatureEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	FDelegateHandle PIEThrottleSetupHandle;
	FDelegateHandle PIEThrottleHandle;
	FDelegateHandle HttpPreExitHandle;
#if WITH_DEV_AUTOMATION_TESTS
	FDelegateHandle SmokeTestStartHandle;
	FDelegateHandle SmokeTestEndHandle;
	FDelegateHandle SmokeTestStartupCompleteHandle;
#endif
	bool bRegisteredCoreTaskNotificationFactory = false;
};
