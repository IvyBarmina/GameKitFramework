#pragma once

#include "CoreMinimal.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DataAsset.h"
#include "Engine/Scene.h"
#include "Rendering/ExponentialHeightFogData.h"
#include "GKitLightingPreset.generated.h"

class UTexture;
class UTextureCube;

/** Static, editable level lighting settings. Applying is explicit and does not run from construction. */
UCLASS(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitLightingPreset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Transform")
	FVector DirectionalLightLocation = FVector(0.0, 0.0, 150.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Transform")
	FRotator DirectionalLightRotation = FRotator(-16.0, -30.0, 130.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Transform")
	FVector DirectionalLightScale = FVector(2.5, 2.5, 2.5);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Component")
	TEnumAsByte<EComponentMobility::Type> DirectionalLightMobility = EComponentMobility::Movable;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Component", meta = (ClampMin = "0.0"))
	float DirectionalLightIntensity = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Component")
	FLinearColor DirectionalLightColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Component")
	bool bDirectionalLightUseTemperature = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Component", meta = (ClampMin = "1000.0", ClampMax = "15000.0"))
	float DirectionalLightTemperature = 6500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Shadows")
	bool bDirectionalLightCastShadows = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Shadows", meta = (ClampMin = "0.0"))
	float DirectionalLightShadowBias = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Shadows", meta = (ClampMin = "0.0"))
	float DirectionalLightDynamicShadowDistance = 6000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Atmosphere")
	bool bDirectionalLightAtmosphereSunLight = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Atmosphere", meta = (ClampMin = "0", ClampMax = "1"))
	int32 DirectionalLightAtmosphereSunIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Atmosphere")
	bool bDirectionalLightCastCloudShadows = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Atmosphere", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DirectionalLightCloudShadowStrength = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Shadows", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ContactShadowCastingIntensity = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Shadows", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ContactShadowNonCastingIntensity = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Shadows", meta = (ClampMin = "0.0"))
	float ContactShadowLength = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Component", meta = (ClampMin = "0.0"))
	float DirectionalLightSourceAngle = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Directional Light|Component", meta = (ClampMin = "0.0"))
	float DirectionalLightSourceSoftAngle = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Light|Transform")
	FVector SkyLightLocation = FVector(0.0, 0.0, 150.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Light|Component")
	TEnumAsByte<EComponentMobility::Type> SkyLightMobility = EComponentMobility::Movable;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Light|Component", meta = (ClampMin = "0.0"))
	float SkyLightIntensity = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Light|Component")
	FLinearColor SkyLightColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Light|Component")
	TEnumAsByte<ESkyLightSourceType> SkyLightSourceType = SLS_SpecifiedCubemap;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Light|Component")
	TSoftObjectPtr<UTextureCube> SkyLightCubemap;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Light|Component", meta = (ClampMin = "0", ClampMax = "360"))
	float SkyLightCubemapAngle = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Light|Component", meta = (ClampMin = "1"))
	int32 SkyLightCubemapResolution = 1024;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Light|Component")
	bool bSkyLightRealTimeCapture = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Light|Component")
	bool bSkyLightLowerHemisphereIsBlack = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Light|Component")
	FLinearColor SkyLightLowerHemisphereColor = FLinearColor::Black;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Light|Component")
	bool bSkyLightCastShadows = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Transform")
	FVector SkyAtmosphereLocation = FVector(0.0, 0.0, 150.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Planet")
	ESkyAtmosphereTransformMode SkyAtmosphereTransformMode = ESkyAtmosphereTransformMode::PlanetTopAtAbsoluteWorldOrigin;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Planet")
	float SkyAtmosphereBottomRadius = 6360.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Planet")
	FColor SkyAtmosphereGroundAlbedo = FColor(170, 170, 170, 255);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Atmosphere")
	float SkyAtmosphereHeight = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Atmosphere")
	float SkyAtmosphereMultiScatteringFactor = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Atmosphere")
	float SkyAtmosphereTraceSampleCountScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Rayleigh")
	float RayleighScatteringScale = 0.0331f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Rayleigh")
	FLinearColor RayleighScattering = FLinearColor(0.175287f, 0.409607f, 1.0f, 30.211479f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Rayleigh")
	float RayleighExponentialDistribution = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Mie")
	float MieScatteringScale = 0.003996f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Mie")
	FLinearColor MieScattering = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Mie")
	float MieAbsorptionScale = 0.000444f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Mie")
	FLinearColor MieAbsorption = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Mie")
	float MieAnisotropy = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Mie")
	float MieExponentialDistribution = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Absorption")
	float OtherAbsorptionScale = 0.001881f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Absorption")
	FLinearColor OtherAbsorption = FLinearColor(0.345561f, 1.0f, 0.045189f, 531.63208f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Absorption")
	FTentDistribution OtherAbsorptionTentDistribution;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky Atmosphere|Art Direction")
	float TransmittanceMinLightElevationAngle = -90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Exponential Height Fog|Transform")
	FVector FogLocation = FVector(0.0, 0.0, 150.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Exponential Height Fog|Component")
	TEnumAsByte<EComponentMobility::Type> FogMobility = EComponentMobility::Movable;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Exponential Height Fog|Component", meta = (ClampMin = "0.0"))
	float FogDensity = 0.02f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Exponential Height Fog|Component", meta = (ClampMin = "0.0"))
	float FogHeightFalloff = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Exponential Height Fog|Component", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FogMaxOpacity = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Exponential Height Fog|Component", meta = (ClampMin = "0.0"))
	float FogStartDistance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Exponential Height Fog|Component", meta = (ClampMin = "0.0"))
	float FogCutoffDistance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Exponential Height Fog|Volumetric Fog")
	bool bEnableVolumetricFog = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Exponential Height Fog|Volumetric Fog")
	float VolumetricFogDistance = 6000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Exponential Height Fog|Volumetric Fog")
	float VolumetricFogScatteringDistribution = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Exponential Height Fog|Second Fog")
	FExponentialHeightFogData SecondFogData;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Volume")
	bool bPostProcessUnbound = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Volume")
	bool bPostProcessEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Volume")
	float PostProcessPriority = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Volume", meta = (ClampMin = "0.0"))
	float PostProcessBlendRadius = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PostProcessBlendWeight = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Exposure")
	TEnumAsByte<EAutoExposureMethod> AutoExposureMethod = AEM_Histogram;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Exposure")
	float AutoExposureBias = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Exposure")
	float AutoExposureMinBrightness = -2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Exposure")
	float AutoExposureMaxBrightness = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Exposure")
	float AutoExposureSpeedUp = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Exposure")
	float AutoExposureSpeedDown = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Bloom")
	TEnumAsByte<EBloomMethod> BloomMethod = BM_SOG;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Bloom")
	float BloomIntensity = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Bloom")
	float BloomThreshold = -0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Bloom")
	float BloomGaussianIntensity = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Bloom")
	TSoftObjectPtr<UTexture> BloomDirtMask;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Bloom")
	float BloomDirtMaskIntensity = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Color Grading")
	FVector4 ColorGainShadows = FVector4(1.09, 1.09, 1.09, 1.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Post Process|Color Grading")
	float ColorCorrectionShadowsMax = 0.09f;

};
