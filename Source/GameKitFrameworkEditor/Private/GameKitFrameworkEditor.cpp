#include "Modules/ModuleManager.h"

class FGameKitFrameworkEditorModule final : public IModuleInterface
{
public:
	void StartupModule() override
	{
	}

	void ShutdownModule() override
	{
	}
};

IMPLEMENT_MODULE(FGameKitFrameworkEditorModule, GameKitFrameworkEditor)
