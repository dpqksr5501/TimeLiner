#pragma once

#include "CoreMinimal.h"

struct ARTISTICSW2026_API FSWExhibitionOptions
{
	/** Invalid exhibition requests stay enabled so callers can display Error and stop. */
	bool bEnabled = false;
	bool bHost = false;
	bool bLocalClient = false;
	bool bRemoteClient = false;
	FString JoinAddress;
	FString Error;

	static FSWExhibitionOptions Parse(const TCHAR* CommandLine);
};
