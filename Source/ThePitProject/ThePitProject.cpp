// Copyright Epic Games, Inc. All Rights Reserved.

#include "ThePitProject.h"
#include "Modules/ModuleManager.h"

#if WITH_EDITOR
void RegisterPitButtonSimulatorTab();
void UnregisterPitButtonSimulatorTab();
#endif

class FThePitProjectModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
#if WITH_EDITOR
		RegisterPitButtonSimulatorTab();
#endif
	}

	virtual void ShutdownModule() override
	{
#if WITH_EDITOR
		UnregisterPitButtonSimulatorTab();
#endif
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE( FThePitProjectModule, ThePitProject, "ThePitProject" );
