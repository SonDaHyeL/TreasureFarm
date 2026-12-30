#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <imm.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

class FFarmModule : public FDefaultGameModuleImpl
{
	virtual void StartupModule() override
	{
#if PLATFORM_WINDOWS
		// Nothing is typed in this game, and Shift+Space, a running jump, also switches a Korean IME. Never in the editor.
		if (IsRunningGame() || !GIsEditor) ::ImmDisableIME(0);
#endif
	}
};
IMPLEMENT_PRIMARY_GAME_MODULE(FFarmModule, FarmTreasure, "FarmTreasure");
