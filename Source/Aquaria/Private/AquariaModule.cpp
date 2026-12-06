#include "Aquaria.h"
#include "Modules/ModuleManager.h"
#include "Tank/AquariaTankIdentity.h"

DEFINE_LOG_CATEGORY(LogAquaria);

class FAquariaModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		AquariaTankIdentity::StartupEditorHooks();
	}

	virtual void ShutdownModule() override
	{
		AquariaTankIdentity::ShutdownEditorHooks();
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FAquariaModule, Aquaria, "Aquaria");
