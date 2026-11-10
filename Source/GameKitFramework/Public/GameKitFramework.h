#pragma once

#include "Modules/ModuleManager.h"

class FGameKitFrameworkModule final : public IModuleInterface
{
public:
	void StartupModule() override;
	void ShutdownModule() override;
};
