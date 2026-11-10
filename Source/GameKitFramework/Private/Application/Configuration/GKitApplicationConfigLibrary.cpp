#include "Application/Configuration/GKitApplicationConfigLibrary.h"

#include "Application/Configuration/GKitApplicationConfig.h"
#include "Application/Configuration/GKitProjectSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitApplicationConfigAccess, Log, All);

UGKitApplicationConfig* UGKitApplicationConfigLibrary::LoadDefaultApplicationConfig()
{
	const UGKitProjectSettings* Settings = GetDefault<UGKitProjectSettings>();
	if (!Settings || Settings->DefaultApplicationConfig.IsNull())
	{
		UE_LOG(LogGKitApplicationConfigAccess, Warning,
			TEXT("No Default Application Config is assigned in Project Settings -> Game -> GameKit Framework."));
		return nullptr;
	}

	UGKitApplicationConfig* ApplicationConfig = Settings->DefaultApplicationConfig.LoadSynchronous();
	if (!IsValid(ApplicationConfig))
	{
		UE_LOG(LogGKitApplicationConfigAccess, Error,
			TEXT("Failed to load Default Application Config '%s'."),
			*Settings->DefaultApplicationConfig.ToSoftObjectPath().ToString());
		return nullptr;
	}

	return ApplicationConfig;
}
