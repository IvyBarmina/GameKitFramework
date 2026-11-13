#include "Lighting/GKitLightingEditorTools.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Editor.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/Selection.h"
#include "Engine/TextureCube.h"
#include "Environment/Lighting/GKitLightingPreset.h"
#include "ScopedTransaction.h"
#include "Subsystems/EditorActorSubsystem.h"

namespace
{
	constexpr TCHAR DefaultPresetPath[] = TEXT("/GameKitFramework/Environment/Lighting/DA_GKitLighting_Default.DA_GKitLighting_Default");
	constexpr float ScalarTolerance = 0.01f;
	constexpr float ColorTolerance = 0.001f;

	struct FLightingSetting
	{
		FString Name;
		FString Current;
		FString Expected;
		bool bMatches = true;
		TFunction<void()> Apply;
	};

	template<typename T>
	bool ValuesMatch(const T& Current, const T& Expected)
	{
		return Current == Expected;
	}

	bool ValuesMatch(const float Current, const float Expected)
	{
		return FMath::IsNearlyEqual(Current, Expected, ScalarTolerance);
	}

	bool ValuesMatch(const double Current, const double Expected)
	{
		return FMath::IsNearlyEqual(Current, Expected, static_cast<double>(ScalarTolerance));
	}

	bool ValuesMatch(const FVector& Current, const FVector& Expected)
	{
		return Current.Equals(Expected, ScalarTolerance);
	}

	bool ValuesMatch(const FRotator& Current, const FRotator& Expected)
	{
		return Current.Equals(Expected, ScalarTolerance);
	}

	bool ValuesMatch(const FLinearColor& Current, const FLinearColor& Expected)
	{
		return Current.Equals(Expected, ColorTolerance);
	}

	bool ValuesMatch(const FVector4& Current, const FVector4& Expected)
	{
		return FMath::IsNearlyEqual(Current.X, Expected.X, ColorTolerance)
			&& FMath::IsNearlyEqual(Current.Y, Expected.Y, ColorTolerance)
			&& FMath::IsNearlyEqual(Current.Z, Expected.Z, ColorTolerance)
			&& FMath::IsNearlyEqual(Current.W, Expected.W, ColorTolerance);
	}

	template<typename T>
	FString FormatValue(const T& Value)
	{
		if constexpr (std::is_enum_v<T>)
		{
			return FString::FromInt(static_cast<int32>(Value));
		}
		else
		{
			return LexToString(Value);
		}
	}

	template<typename TEnum>
	FString FormatValue(const TEnumAsByte<TEnum>& Value)
	{
		return FString::FromInt(static_cast<int32>(Value.GetValue()));
	}

	FString FormatValue(const bool Value)
	{
		return Value ? TEXT("true") : TEXT("false");
	}

	FString FormatValue(const float Value)
	{
		return FString::SanitizeFloat(Value);
	}

	FString FormatValue(const double Value)
	{
		return FString::SanitizeFloat(Value);
	}

	FString FormatValue(const FVector& Value)
	{
		return Value.ToCompactString();
	}

	FString FormatValue(const FRotator& Value)
	{
		return Value.ToCompactString();
	}

	FString FormatValue(const FLinearColor& Value)
	{
		return Value.ToString();
	}

	FString FormatValue(const FVector4& Value)
	{
		return FString::Printf(TEXT("(X=%g,Y=%g,Z=%g,W=%g)"), Value.X, Value.Y, Value.Z, Value.W);
	}

	FString FormatValue(const FColor& Value)
	{
		return Value.ToString();
	}

	template<typename TObject>
	FString FormatObject(const TObject* Object)
	{
		return Object ? Object->GetPathName() : TEXT("None");
	}

	template<typename TValue, typename TSetter>
	void AddSetting(TArray<FLightingSetting>& OutSettings, const TCHAR* Name, const TValue& Current, const TValue& Expected, TSetter&& Setter)
	{
		FLightingSetting& Setting = OutSettings.AddDefaulted_GetRef();
		Setting.Name = Name;
		Setting.Current = FormatValue(Current);
		Setting.Expected = FormatValue(Expected);
		Setting.bMatches = ValuesMatch(Current, Expected);
		Setting.Apply = [Expected, Setter = Forward<TSetter>(Setter)]() mutable
		{
			Setter(Expected);
		};
	}

	template<typename TObject, typename TSetter>
	void AddObjectSetting(TArray<FLightingSetting>& OutSettings, const TCHAR* Name, TObject* Current, TObject* Expected, TSetter&& Setter)
	{
		FLightingSetting& Setting = OutSettings.AddDefaulted_GetRef();
		Setting.Name = Name;
		Setting.Current = FormatObject(Current);
		Setting.Expected = FormatObject(Expected);
		Setting.bMatches = Current == Expected;
		Setting.Apply = [Expected, Setter = Forward<TSetter>(Setter)]() mutable
		{
			Setter(Expected);
		};
	}

	int32 GetDifferences(const TArray<FLightingSetting>& Settings)
	{
		int32 Count = 0;
		for (const FLightingSetting& Setting : Settings)
		{
			Count += Setting.bMatches ? 0 : 1;
		}
		return Count;
	}

	FString FormatDifferences(const TArray<FLightingSetting>& Settings)
	{
		TArray<FString> Lines;
		for (const FLightingSetting& Setting : Settings)
		{
			if (!Setting.bMatches)
			{
				Lines.Add(FString::Printf(TEXT("%s: Current %s | Expected %s"), *Setting.Name, *Setting.Current, *Setting.Expected));
			}
		}
		return FString::Join(Lines, TEXT("\n"));
	}

	UGKitLightingPreset* LoadDefaultPreset()
	{
		return LoadObject<UGKitLightingPreset>(nullptr, DefaultPresetPath);
	}

	AActor* GetSelectedActor(TArray<AActor*>& OutActors)
	{
		OutActors.Reset();
		if (!GEditor)
		{
			return nullptr;
		}

		if (USelection* SelectedActors = GEditor->GetSelectedActors())
		{
			for (FSelectionIterator It(*SelectedActors); It; ++It)
			{
				if (AActor* Actor = Cast<AActor>(*It))
				{
					OutActors.Add(Actor);
				}
			}
		}
		return OutActors.Num() == 1 ? OutActors[0] : nullptr;
	}

	UObject* FindTarget(AActor* Actor, const EGKitLightingType Type)
	{
		if (!IsValid(Actor))
		{
			return nullptr;
		}

		switch (Type)
		{
		case EGKitLightingType::DirectionalLight:
			return Actor->FindComponentByClass<UDirectionalLightComponent>();
		case EGKitLightingType::SkyLight:
			return Actor->FindComponentByClass<USkyLightComponent>();
		case EGKitLightingType::SkyAtmosphere:
			return Actor->FindComponentByClass<USkyAtmosphereComponent>();
		case EGKitLightingType::HeightFog:
			return Actor->FindComponentByClass<UExponentialHeightFogComponent>();
		case EGKitLightingType::PostProcess:
			if (APostProcessVolume* Volume = Cast<APostProcessVolume>(Actor))
			{
				return Volume;
			}
			return Actor->FindComponentByClass<UPostProcessComponent>();
		default:
			return nullptr;
		}
	}

	FString GetTypeName(const EGKitLightingType Type)
	{
		switch (Type)
		{
		case EGKitLightingType::DirectionalLight: return TEXT("Directional Light");
		case EGKitLightingType::SkyLight: return TEXT("SkyLight");
		case EGKitLightingType::SkyAtmosphere: return TEXT("Sky Atmosphere");
		case EGKitLightingType::HeightFog: return TEXT("Exponential Height Fog");
		case EGKitLightingType::PostProcess: return TEXT("Post Process");
		default: return TEXT("Lighting");
		}
	}

	void AddDirectionalSettings(TArray<FLightingSetting>& Settings, UDirectionalLightComponent* Light, const UGKitLightingPreset& Preset)
	{
		AddSetting(Settings, TEXT("Location"), Light->GetComponentLocation(), Preset.DirectionalLightLocation, [Light](const FVector& V) { Light->SetWorldLocation(V); });
		AddSetting(Settings, TEXT("Rotation"), Light->GetComponentRotation(), Preset.DirectionalLightRotation, [Light](const FRotator& V) { Light->SetWorldRotation(V); });
		AddSetting(Settings, TEXT("Scale"), Light->GetComponentScale(), Preset.DirectionalLightScale, [Light](const FVector& V) { Light->SetWorldScale3D(V); });
		AddSetting(Settings, TEXT("Mobility"), Light->Mobility.GetValue(), Preset.DirectionalLightMobility.GetValue(), [Light](EComponentMobility::Type V) { Light->SetMobility(V); });
		AddSetting(Settings, TEXT("Intensity"), Light->Intensity, Preset.DirectionalLightIntensity, [Light](float V) { Light->SetIntensity(V); });
		AddSetting(Settings, TEXT("Light Color"), Light->GetLightColor(), Preset.DirectionalLightColor, [Light](const FLinearColor& V) { Light->SetLightColor(V, false); });
		AddSetting(Settings, TEXT("Use Temperature"), static_cast<bool>(Light->bUseTemperature), Preset.bDirectionalLightUseTemperature, [Light](bool V) { Light->SetUseTemperature(V); });
		AddSetting(Settings, TEXT("Temperature"), Light->Temperature, Preset.DirectionalLightTemperature, [Light](float V) { Light->SetTemperature(V); });
		AddSetting(Settings, TEXT("Cast Shadows"), static_cast<bool>(Light->CastShadows), Preset.bDirectionalLightCastShadows, [Light](bool V) { Light->SetCastShadows(V); });
		AddSetting(Settings, TEXT("Shadow Bias"), Light->ShadowBias, Preset.DirectionalLightShadowBias, [Light](float V) { Light->SetShadowBias(V); });
		AddSetting(Settings, TEXT("Dynamic Shadow Distance Movable"), Light->DynamicShadowDistanceMovableLight, Preset.DirectionalLightDynamicShadowDistance, [Light](float V) { Light->SetDynamicShadowDistanceMovableLight(V); });
		AddSetting(Settings, TEXT("Atmosphere Sun Light"), static_cast<bool>(Light->bAtmosphereSunLight), Preset.bDirectionalLightAtmosphereSunLight, [Light](bool V) { Light->SetAtmosphereSunLight(V); });
		AddSetting(Settings, TEXT("Atmosphere Sun Light Index"), Light->AtmosphereSunLightIndex, Preset.DirectionalLightAtmosphereSunIndex, [Light](int32 V) { Light->SetAtmosphereSunLightIndex(V); });
		AddSetting(Settings, TEXT("Cast Cloud Shadows"), static_cast<bool>(Light->bCastCloudShadows), Preset.bDirectionalLightCastCloudShadows, [Light](bool V) { Light->bCastCloudShadows = V; });
		AddSetting(Settings, TEXT("Cloud Shadow Strength"), Light->CloudShadowStrength, Preset.DirectionalLightCloudShadowStrength, [Light](float V) { Light->CloudShadowStrength = V; });
		AddSetting(Settings, TEXT("Contact Shadow Casting Intensity"), Light->ContactShadowCastingIntensity, Preset.ContactShadowCastingIntensity, [Light](float V) { Light->ContactShadowCastingIntensity = V; });
		AddSetting(Settings, TEXT("Contact Shadow Non-Casting Intensity"), Light->ContactShadowNonCastingIntensity, Preset.ContactShadowNonCastingIntensity, [Light](float V) { Light->ContactShadowNonCastingIntensity = V; });
		AddSetting(Settings, TEXT("Contact Shadow Length"), Light->ContactShadowLength, Preset.ContactShadowLength, [Light](float V) { Light->ContactShadowLength = V; });
		AddSetting(Settings, TEXT("Source Angle"), Light->LightSourceAngle, Preset.DirectionalLightSourceAngle, [Light](float V) { Light->SetLightSourceAngle(V); });
		AddSetting(Settings, TEXT("Source Soft Angle"), Light->LightSourceSoftAngle, Preset.DirectionalLightSourceSoftAngle, [Light](float V) { Light->SetLightSourceSoftAngle(V); });
	}

	void AddSkyLightSettings(TArray<FLightingSetting>& Settings, USkyLightComponent* Light, const UGKitLightingPreset& Preset)
	{
		AddSetting(Settings, TEXT("Location"), Light->GetComponentLocation(), Preset.SkyLightLocation, [Light](const FVector& V) { Light->SetWorldLocation(V); });
		AddSetting(Settings, TEXT("Mobility"), Light->Mobility.GetValue(), Preset.SkyLightMobility.GetValue(), [Light](EComponentMobility::Type V) { Light->SetMobility(V); });
		AddSetting(Settings, TEXT("Intensity"), Light->Intensity, Preset.SkyLightIntensity, [Light](float V) { Light->SetIntensity(V); });
		AddSetting(Settings, TEXT("Light Color"), Light->GetLightColor(), Preset.SkyLightColor, [Light](const FLinearColor& V) { Light->SetLightColor(V); });
		AddSetting(Settings, TEXT("Source Type"), Light->SourceType, Preset.SkyLightSourceType, [Light](TEnumAsByte<ESkyLightSourceType> V) { Light->SourceType = V; });
		AddObjectSetting(Settings, TEXT("Cubemap"), Light->Cubemap.Get(), Preset.SkyLightCubemap.LoadSynchronous(), [Light](UTextureCube* V) { Light->SetCubemap(V); });
		AddSetting(Settings, TEXT("Cubemap Angle"), Light->SourceCubemapAngle, Preset.SkyLightCubemapAngle, [Light](float V) { Light->SetSourceCubemapAngle(V); });
		AddSetting(Settings, TEXT("Cubemap Resolution"), Light->CubemapResolution, Preset.SkyLightCubemapResolution, [Light](int32 V) { Light->CubemapResolution = V; });
		AddSetting(Settings, TEXT("Real Time Capture"), Light->bRealTimeCapture, Preset.bSkyLightRealTimeCapture, [Light](bool V) { Light->bRealTimeCapture = V; });
		AddSetting(Settings, TEXT("Lower Hemisphere Is Black"), Light->bLowerHemisphereIsBlack, Preset.bSkyLightLowerHemisphereIsBlack, [Light](bool V) { Light->bLowerHemisphereIsBlack = V; });
		AddSetting(Settings, TEXT("Lower Hemisphere Color"), Light->LowerHemisphereColor, Preset.SkyLightLowerHemisphereColor, [Light](const FLinearColor& V) { Light->SetLowerHemisphereColor(V); });
		AddSetting(Settings, TEXT("Cast Shadows"), static_cast<bool>(Light->CastShadows), Preset.bSkyLightCastShadows, [Light](bool V) { Light->SetCastShadows(V); });
	}

	void AddSkyAtmosphereSettings(TArray<FLightingSetting>& Settings, USkyAtmosphereComponent* Atmosphere, const UGKitLightingPreset& Preset)
	{
		AddSetting(Settings, TEXT("Location"), Atmosphere->GetComponentLocation(), Preset.SkyAtmosphereLocation, [Atmosphere](const FVector& V) { Atmosphere->SetWorldLocation(V); });
		AddSetting(Settings, TEXT("Transform Mode"), Atmosphere->TransformMode, Preset.SkyAtmosphereTransformMode, [Atmosphere](ESkyAtmosphereTransformMode V) { Atmosphere->TransformMode = V; });
		AddSetting(Settings, TEXT("Bottom Radius"), Atmosphere->BottomRadius, Preset.SkyAtmosphereBottomRadius, [Atmosphere](float V) { Atmosphere->SetBottomRadius(V); });
		AddSetting(Settings, TEXT("Ground Albedo"), Atmosphere->GroundAlbedo, Preset.SkyAtmosphereGroundAlbedo, [Atmosphere](const FColor& V) { Atmosphere->SetGroundAlbedo(V); });
		AddSetting(Settings, TEXT("Atmosphere Height"), Atmosphere->AtmosphereHeight, Preset.SkyAtmosphereHeight, [Atmosphere](float V) { Atmosphere->SetAtmosphereHeight(V); });
		AddSetting(Settings, TEXT("Multi Scattering Factor"), Atmosphere->MultiScatteringFactor, Preset.SkyAtmosphereMultiScatteringFactor, [Atmosphere](float V) { Atmosphere->SetMultiScatteringFactor(V); });
		AddSetting(Settings, TEXT("Trace Sample Count Scale"), Atmosphere->TraceSampleCountScale, Preset.SkyAtmosphereTraceSampleCountScale, [Atmosphere](float V) { Atmosphere->TraceSampleCountScale = V; });
		AddSetting(Settings, TEXT("Rayleigh Scattering Scale"), Atmosphere->RayleighScatteringScale, Preset.RayleighScatteringScale, [Atmosphere](float V) { Atmosphere->SetRayleighScatteringScale(V); });
		AddSetting(Settings, TEXT("Rayleigh Scattering"), Atmosphere->RayleighScattering, Preset.RayleighScattering, [Atmosphere](const FLinearColor& V) { Atmosphere->SetRayleighScattering(V); });
		AddSetting(Settings, TEXT("Rayleigh Exponential Distribution"), Atmosphere->RayleighExponentialDistribution, Preset.RayleighExponentialDistribution, [Atmosphere](float V) { Atmosphere->SetRayleighExponentialDistribution(V); });
		AddSetting(Settings, TEXT("Mie Scattering Scale"), Atmosphere->MieScatteringScale, Preset.MieScatteringScale, [Atmosphere](float V) { Atmosphere->SetMieScatteringScale(V); });
		AddSetting(Settings, TEXT("Mie Scattering"), Atmosphere->MieScattering, Preset.MieScattering, [Atmosphere](const FLinearColor& V) { Atmosphere->SetMieScattering(V); });
		AddSetting(Settings, TEXT("Mie Absorption Scale"), Atmosphere->MieAbsorptionScale, Preset.MieAbsorptionScale, [Atmosphere](float V) { Atmosphere->SetMieAbsorptionScale(V); });
		AddSetting(Settings, TEXT("Mie Absorption"), Atmosphere->MieAbsorption, Preset.MieAbsorption, [Atmosphere](const FLinearColor& V) { Atmosphere->SetMieAbsorption(V); });
		AddSetting(Settings, TEXT("Mie Anisotropy"), Atmosphere->MieAnisotropy, Preset.MieAnisotropy, [Atmosphere](float V) { Atmosphere->SetMieAnisotropy(V); });
		AddSetting(Settings, TEXT("Mie Exponential Distribution"), Atmosphere->MieExponentialDistribution, Preset.MieExponentialDistribution, [Atmosphere](float V) { Atmosphere->SetMieExponentialDistribution(V); });
		AddSetting(Settings, TEXT("Other Absorption Scale"), Atmosphere->OtherAbsorptionScale, Preset.OtherAbsorptionScale, [Atmosphere](float V) { Atmosphere->SetOtherAbsorptionScale(V); });
		AddSetting(Settings, TEXT("Other Absorption"), Atmosphere->OtherAbsorption, Preset.OtherAbsorption, [Atmosphere](const FLinearColor& V) { Atmosphere->SetOtherAbsorption(V); });
		AddSetting(Settings, TEXT("Other Absorption Tip Altitude"), Atmosphere->OtherTentDistribution.TipAltitude, Preset.OtherAbsorptionTentDistribution.TipAltitude, [Atmosphere](float V) { Atmosphere->OtherTentDistribution.TipAltitude = V; });
		AddSetting(Settings, TEXT("Other Absorption Tip Value"), Atmosphere->OtherTentDistribution.TipValue, Preset.OtherAbsorptionTentDistribution.TipValue, [Atmosphere](float V) { Atmosphere->OtherTentDistribution.TipValue = V; });
		AddSetting(Settings, TEXT("Other Absorption Width"), Atmosphere->OtherTentDistribution.Width, Preset.OtherAbsorptionTentDistribution.Width, [Atmosphere](float V) { Atmosphere->OtherTentDistribution.Width = V; });
		AddSetting(Settings, TEXT("Transmittance Min Light Elevation Angle"), Atmosphere->TransmittanceMinLightElevationAngle, Preset.TransmittanceMinLightElevationAngle, [Atmosphere](float V) { Atmosphere->SetTransmittanceMinLightElevationAngle(V); });
	}

	void AddHeightFogSettings(TArray<FLightingSetting>& Settings, UExponentialHeightFogComponent* Fog, const UGKitLightingPreset& Preset)
	{
		AddSetting(Settings, TEXT("Location"), Fog->GetComponentLocation(), Preset.FogLocation, [Fog](const FVector& V) { Fog->SetWorldLocation(V); });
		AddSetting(Settings, TEXT("Mobility"), Fog->Mobility.GetValue(), Preset.FogMobility.GetValue(), [Fog](EComponentMobility::Type V) { Fog->SetMobility(V); });
		AddSetting(Settings, TEXT("Fog Density"), Fog->FogDensity, Preset.FogDensity, [Fog](float V) { Fog->SetFogDensity(V); });
		AddSetting(Settings, TEXT("Fog Height Falloff"), Fog->FogHeightFalloff, Preset.FogHeightFalloff, [Fog](float V) { Fog->SetFogHeightFalloff(V); });
		AddSetting(Settings, TEXT("Fog Max Opacity"), Fog->FogMaxOpacity, Preset.FogMaxOpacity, [Fog](float V) { Fog->SetFogMaxOpacity(V); });
		AddSetting(Settings, TEXT("Start Distance"), Fog->StartDistance, Preset.FogStartDistance, [Fog](float V) { Fog->SetStartDistance(V); });
		AddSetting(Settings, TEXT("Cutoff Distance"), Fog->FogCutoffDistance, Preset.FogCutoffDistance, [Fog](float V) { Fog->SetFogCutoffDistance(V); });
		AddSetting(Settings, TEXT("Volumetric Fog Enabled"), Fog->bEnableVolumetricFog, Preset.bEnableVolumetricFog, [Fog](bool V) { Fog->bEnableVolumetricFog = V; });
		AddSetting(Settings, TEXT("Volumetric Fog Distance"), Fog->VolumetricFogDistance, Preset.VolumetricFogDistance, [Fog](float V) { Fog->SetVolumetricFogDistance(V); });
		AddSetting(Settings, TEXT("Volumetric Fog Scattering Distribution"), Fog->VolumetricFogScatteringDistribution, Preset.VolumetricFogScatteringDistribution, [Fog](float V) { Fog->SetVolumetricFogScatteringDistribution(V); });
		AddSetting(Settings, TEXT("Second Fog Density"), Fog->SecondFogData.FogDensity, Preset.SecondFogData.FogDensity, [Fog](float V) { FExponentialHeightFogData D = Fog->SecondFogData; D.FogDensity = V; Fog->SetSecondFogData(D); });
		AddSetting(Settings, TEXT("Second Fog Height Falloff"), Fog->SecondFogData.FogHeightFalloff, Preset.SecondFogData.FogHeightFalloff, [Fog](float V) { FExponentialHeightFogData D = Fog->SecondFogData; D.FogHeightFalloff = V; Fog->SetSecondFogData(D); });
		AddSetting(Settings, TEXT("Second Fog Height Offset"), Fog->SecondFogData.FogHeightOffset, Preset.SecondFogData.FogHeightOffset, [Fog](float V) { FExponentialHeightFogData D = Fog->SecondFogData; D.FogHeightOffset = V; Fog->SetSecondFogData(D); });
	}

	void AddPostProcessSettings(TArray<FLightingSetting>& Settings, UObject* Target, const UGKitLightingPreset& Preset)
	{
		FPostProcessSettings* PostSettings = nullptr;
		if (APostProcessVolume* Volume = Cast<APostProcessVolume>(Target))
		{
			PostSettings = &Volume->Settings;
			AddSetting(Settings, TEXT("Enabled"), static_cast<bool>(Volume->bEnabled), Preset.bPostProcessEnabled, [Volume](bool V) { Volume->bEnabled = V; });
			AddSetting(Settings, TEXT("Unbound"), static_cast<bool>(Volume->bUnbound), Preset.bPostProcessUnbound, [Volume](bool V) { Volume->bUnbound = V; });
			AddSetting(Settings, TEXT("Priority"), Volume->Priority, Preset.PostProcessPriority, [Volume](float V) { Volume->Priority = V; });
			AddSetting(Settings, TEXT("Blend Radius"), Volume->BlendRadius, Preset.PostProcessBlendRadius, [Volume](float V) { Volume->BlendRadius = V; });
			AddSetting(Settings, TEXT("Blend Weight"), Volume->BlendWeight, Preset.PostProcessBlendWeight, [Volume](float V) { Volume->BlendWeight = V; });
		}
		else if (UPostProcessComponent* Component = Cast<UPostProcessComponent>(Target))
		{
			PostSettings = &Component->Settings;
			AddSetting(Settings, TEXT("Enabled"), static_cast<bool>(Component->bEnabled), Preset.bPostProcessEnabled, [Component](bool V) { Component->bEnabled = V; });
			AddSetting(Settings, TEXT("Unbound"), static_cast<bool>(Component->bUnbound), Preset.bPostProcessUnbound, [Component](bool V) { Component->bUnbound = V; });
			AddSetting(Settings, TEXT("Priority"), Component->Priority, Preset.PostProcessPriority, [Component](float V) { Component->Priority = V; });
			AddSetting(Settings, TEXT("Blend Radius"), Component->BlendRadius, Preset.PostProcessBlendRadius, [Component](float V) { Component->BlendRadius = V; });
			AddSetting(Settings, TEXT("Blend Weight"), Component->BlendWeight, Preset.PostProcessBlendWeight, [Component](float V) { Component->BlendWeight = V; });
		}

		if (!PostSettings)
		{
			return;
		}

		FPostProcessSettings* S = PostSettings;
		AddSetting(Settings, TEXT("Exposure Method"), S->AutoExposureMethod, Preset.AutoExposureMethod, [S](TEnumAsByte<EAutoExposureMethod> V) { S->AutoExposureMethod = V; });
		AddSetting(Settings, TEXT("Override Exposure Method"), static_cast<bool>(S->bOverride_AutoExposureMethod), true, [S](bool V) { S->bOverride_AutoExposureMethod = V; });
		AddSetting(Settings, TEXT("Exposure Bias"), S->AutoExposureBias, Preset.AutoExposureBias, [S](float V) { S->AutoExposureBias = V; });
		AddSetting(Settings, TEXT("Override Exposure Bias"), static_cast<bool>(S->bOverride_AutoExposureBias), true, [S](bool V) { S->bOverride_AutoExposureBias = V; });
		AddSetting(Settings, TEXT("Exposure Min Brightness"), S->AutoExposureMinBrightness, Preset.AutoExposureMinBrightness, [S](float V) { S->AutoExposureMinBrightness = V; });
		AddSetting(Settings, TEXT("Override Exposure Min Brightness"), static_cast<bool>(S->bOverride_AutoExposureMinBrightness), true, [S](bool V) { S->bOverride_AutoExposureMinBrightness = V; });
		AddSetting(Settings, TEXT("Exposure Max Brightness"), S->AutoExposureMaxBrightness, Preset.AutoExposureMaxBrightness, [S](float V) { S->AutoExposureMaxBrightness = V; });
		AddSetting(Settings, TEXT("Override Exposure Max Brightness"), static_cast<bool>(S->bOverride_AutoExposureMaxBrightness), true, [S](bool V) { S->bOverride_AutoExposureMaxBrightness = V; });
		AddSetting(Settings, TEXT("Exposure Speed Up"), S->AutoExposureSpeedUp, Preset.AutoExposureSpeedUp, [S](float V) { S->AutoExposureSpeedUp = V; });
		AddSetting(Settings, TEXT("Override Exposure Speed Up"), static_cast<bool>(S->bOverride_AutoExposureSpeedUp), true, [S](bool V) { S->bOverride_AutoExposureSpeedUp = V; });
		AddSetting(Settings, TEXT("Exposure Speed Down"), S->AutoExposureSpeedDown, Preset.AutoExposureSpeedDown, [S](float V) { S->AutoExposureSpeedDown = V; });
		AddSetting(Settings, TEXT("Override Exposure Speed Down"), static_cast<bool>(S->bOverride_AutoExposureSpeedDown), true, [S](bool V) { S->bOverride_AutoExposureSpeedDown = V; });
		AddSetting(Settings, TEXT("Bloom Method"), S->BloomMethod, Preset.BloomMethod, [S](TEnumAsByte<EBloomMethod> V) { S->BloomMethod = V; });
		AddSetting(Settings, TEXT("Override Bloom Method"), static_cast<bool>(S->bOverride_BloomMethod), true, [S](bool V) { S->bOverride_BloomMethod = V; });
		AddSetting(Settings, TEXT("Bloom Intensity"), S->BloomIntensity, Preset.BloomIntensity, [S](float V) { S->BloomIntensity = V; });
		AddSetting(Settings, TEXT("Override Bloom Intensity"), static_cast<bool>(S->bOverride_BloomIntensity), true, [S](bool V) { S->bOverride_BloomIntensity = V; });
		AddSetting(Settings, TEXT("Bloom Threshold"), S->BloomThreshold, Preset.BloomThreshold, [S](float V) { S->BloomThreshold = V; });
		AddSetting(Settings, TEXT("Override Bloom Threshold"), static_cast<bool>(S->bOverride_BloomThreshold), true, [S](bool V) { S->bOverride_BloomThreshold = V; });
		AddSetting(Settings, TEXT("Bloom Gaussian Intensity"), S->BloomGaussianIntensity, Preset.BloomGaussianIntensity, [S](float V) { S->BloomGaussianIntensity = V; });
		AddSetting(Settings, TEXT("Override Bloom Gaussian Intensity"), static_cast<bool>(S->bOverride_BloomGaussianIntensity), true, [S](bool V) { S->bOverride_BloomGaussianIntensity = V; });
		AddObjectSetting(Settings, TEXT("Bloom Dirt Mask"), S->BloomDirtMask.Get(), Preset.BloomDirtMask.LoadSynchronous(), [S](UTexture* V) { S->BloomDirtMask = V; });
		AddSetting(Settings, TEXT("Override Bloom Dirt Mask"), static_cast<bool>(S->bOverride_BloomDirtMask), true, [S](bool V) { S->bOverride_BloomDirtMask = V; });
		AddSetting(Settings, TEXT("Bloom Dirt Mask Intensity"), S->BloomDirtMaskIntensity, Preset.BloomDirtMaskIntensity, [S](float V) { S->BloomDirtMaskIntensity = V; });
		AddSetting(Settings, TEXT("Override Bloom Dirt Mask Intensity"), static_cast<bool>(S->bOverride_BloomDirtMaskIntensity), true, [S](bool V) { S->bOverride_BloomDirtMaskIntensity = V; });
		AddSetting(Settings, TEXT("Shadow Color Gain"), S->ColorGainShadows, Preset.ColorGainShadows, [S](const FVector4& V) { S->ColorGainShadows = V; });
		AddSetting(Settings, TEXT("Override Shadow Color Gain"), static_cast<bool>(S->bOverride_ColorGainShadows), true, [S](bool V) { S->bOverride_ColorGainShadows = V; });
		AddSetting(Settings, TEXT("Shadow Color Correction Max"), S->ColorCorrectionShadowsMax, Preset.ColorCorrectionShadowsMax, [S](float V) { S->ColorCorrectionShadowsMax = V; });
		AddSetting(Settings, TEXT("Override Shadow Color Correction Max"), static_cast<bool>(S->bOverride_ColorCorrectionShadowsMax), true, [S](bool V) { S->bOverride_ColorCorrectionShadowsMax = V; });
	}

	bool BuildSettings(AActor* Actor, const EGKitLightingType Type, const UGKitLightingPreset& Preset, UObject*& OutTarget, TArray<FLightingSetting>& OutSettings)
	{
		OutTarget = FindTarget(Actor, Type);
		if (!OutTarget)
		{
			return false;
		}

		switch (Type)
		{
		case EGKitLightingType::DirectionalLight:
			AddDirectionalSettings(OutSettings, CastChecked<UDirectionalLightComponent>(OutTarget), Preset);
			break;
		case EGKitLightingType::SkyLight:
			AddSkyLightSettings(OutSettings, CastChecked<USkyLightComponent>(OutTarget), Preset);
			break;
		case EGKitLightingType::SkyAtmosphere:
			AddSkyAtmosphereSettings(OutSettings, CastChecked<USkyAtmosphereComponent>(OutTarget), Preset);
			break;
		case EGKitLightingType::HeightFog:
			AddHeightFogSettings(OutSettings, CastChecked<UExponentialHeightFogComponent>(OutTarget), Preset);
			break;
		case EGKitLightingType::PostProcess:
			AddPostProcessSettings(OutSettings, OutTarget, Preset);
			break;
		default:
			return false;
		}
		return !OutSettings.IsEmpty();
	}

	FGKitLightingOperationResult MakeCheckResult(AActor* Actor, const EGKitLightingType Type, const TArray<FLightingSetting>& Settings)
	{
		FGKitLightingOperationResult Result;
		Result.bSucceeded = true;
		const int32 DifferenceCount = GetDifferences(Settings);
		if (DifferenceCount == 0)
		{
			Result.Message = FText::Format(
				NSLOCTEXT("GKitLightingTools", "LightingCheckMatches", "Check {0} on '{1}': all {2} profile settings match."),
				FText::FromString(GetTypeName(Type)), FText::FromString(Actor->GetActorLabel()), FText::AsNumber(Settings.Num()));
		}
		else
		{
			Result.Message = FText::Format(
				NSLOCTEXT("GKitLightingTools", "LightingCheckDiffs", "Check {0} on '{1}': {2} of {3} settings differ.\n{4}"),
				FText::FromString(GetTypeName(Type)), FText::FromString(Actor->GetActorLabel()), FText::AsNumber(DifferenceCount),
				FText::AsNumber(Settings.Num()), FText::FromString(FormatDifferences(Settings)));
		}
		return Result;
	}
}

int32 FGKitLightingEditorTools::GetSelectedActorCount()
{
	TArray<AActor*> Actors;
	GetSelectedActor(Actors);
	return Actors.Num();
}

AActor* FGKitLightingEditorTools::GetSingleSelectedActor()
{
	TArray<AActor*> Actors;
	return GetSelectedActor(Actors);
}

bool FGKitLightingEditorTools::CanOperateOnSelection(const EGKitLightingType Type)
{
	AActor* Actor = GetSingleSelectedActor();
	return Actor && FindTarget(Actor, Type) != nullptr;
}

FText FGKitLightingEditorTools::GetSelectionStatus()
{
	TArray<AActor*> Actors;
	AActor* Actor = GetSelectedActor(Actors);
	if (Actors.Num() > 1)
	{
		return FText::Format(NSLOCTEXT("GKitLightingTools", "MultipleActorsSelected", "Selected actors: {0}. Select exactly one Actor; lighting operations are disabled."), FText::AsNumber(Actors.Num()));
	}
	if (!Actor)
	{
		return NSLOCTEXT("GKitLightingTools", "NoActorSelected", "Selected Actor: none. Select one lighting Actor or an Actor with a matching component.");
	}

	TArray<FString> SupportedTypes;
	for (const EGKitLightingType Type : { EGKitLightingType::DirectionalLight, EGKitLightingType::SkyLight, EGKitLightingType::SkyAtmosphere, EGKitLightingType::HeightFog, EGKitLightingType::PostProcess })
	{
		if (FindTarget(Actor, Type))
		{
			SupportedTypes.Add(GetTypeName(Type));
		}
	}
	const FString SupportSummary = SupportedTypes.IsEmpty() ? TEXT("no supported lighting component") : FString::Join(SupportedTypes, TEXT(", "));
	return FText::Format(NSLOCTEXT("GKitLightingTools", "SelectedActorStatus", "Selected Actor: {0}. Available operations: {1}."), FText::FromString(Actor->GetActorLabel()), FText::FromString(SupportSummary));
}

FGKitLightingOperationResult FGKitLightingEditorTools::CheckSelected(const EGKitLightingType Type)
{
	FGKitLightingOperationResult Result;
	TArray<AActor*> Actors;
	AActor* Actor = GetSelectedActor(Actors);
	if (!Actor)
	{
		Result.Message = Actors.Num() > 1
			? FText::Format(NSLOCTEXT("GKitLightingTools", "ChooseOneActor", "Select one Actor before checking {0}; {1} Actors are selected."), FText::FromString(GetTypeName(Type)), FText::AsNumber(Actors.Num()))
			: FText::Format(NSLOCTEXT("GKitLightingTools", "SelectActorToCheck", "Select one Actor before checking {0}."), FText::FromString(GetTypeName(Type)));
		return Result;
	}

	UGKitLightingPreset* Preset = LoadDefaultPreset();
	if (!Preset)
	{
		Result.Message = NSLOCTEXT("GKitLightingTools", "MissingPreset", "DA_GKitLighting_Default could not be loaded.");
		return Result;
	}

	UObject* Target = nullptr;
	TArray<FLightingSetting> Settings;
	if (!BuildSettings(Actor, Type, *Preset, Target, Settings))
	{
		Result.Message = FText::Format(NSLOCTEXT("GKitLightingTools", "UnsupportedActor", "'{0}' has no {1} to check."), FText::FromString(Actor->GetActorLabel()), FText::FromString(GetTypeName(Type)));
		return Result;
	}
	return MakeCheckResult(Actor, Type, Settings);
}

FGKitLightingOperationResult FGKitLightingEditorTools::SetupSelected(const EGKitLightingType Type)
{
	FGKitLightingOperationResult Result;
	TArray<AActor*> Actors;
	AActor* Actor = GetSelectedActor(Actors);
	if (!Actor)
	{
		Result.Message = Actors.Num() > 1
			? FText::Format(NSLOCTEXT("GKitLightingTools", "ChooseOneActorSetup", "Select one Actor before setting up {0}; {1} Actors are selected."), FText::FromString(GetTypeName(Type)), FText::AsNumber(Actors.Num()))
			: FText::Format(NSLOCTEXT("GKitLightingTools", "SelectActorToSetup", "Select one Actor before setting up {0}."), FText::FromString(GetTypeName(Type)));
		return Result;
	}

	UGKitLightingPreset* Preset = LoadDefaultPreset();
	if (!Preset)
	{
		Result.Message = NSLOCTEXT("GKitLightingTools", "MissingPresetSetup", "DA_GKitLighting_Default could not be loaded.");
		return Result;
	}

	UObject* Target = nullptr;
	TArray<FLightingSetting> Settings;
	if (!BuildSettings(Actor, Type, *Preset, Target, Settings))
	{
		Result.Message = FText::Format(NSLOCTEXT("GKitLightingTools", "UnsupportedActorSetup", "'{0}' has no {1} to set up."), FText::FromString(Actor->GetActorLabel()), FText::FromString(GetTypeName(Type)));
		return Result;
	}

	const int32 DifferenceCount = GetDifferences(Settings);
	if (DifferenceCount == 0)
	{
		Result.bSucceeded = true;
		Result.Message = FText::Format(NSLOCTEXT("GKitLightingTools", "AlreadyConfigured", "Setup {0} on '{1}': no changes needed; all {2} profile settings already match."), FText::FromString(GetTypeName(Type)), FText::FromString(Actor->GetActorLabel()), FText::AsNumber(Settings.Num()));
		return Result;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("GKitLightingTools", "SetupLightingSettingsTransaction", "Setup GKit Lighting Settings"));
	Actor->Modify();
	Target->Modify();
	for (FLightingSetting& Setting : Settings)
	{
		if (!Setting.bMatches)
		{
			Setting.Apply();
		}
	}

	Target->PostEditChange();
	Actor->MarkPackageDirty();
	if (GEditor)
	{
		GEditor->RedrawLevelEditingViewports();
	}

	Result.bSucceeded = true;
	Result.bChanged = true;
	Result.Message = FText::Format(NSLOCTEXT("GKitLightingTools", "SetupComplete", "Setup {0} on '{1}': applied {2} changed settings. Other lighting Actors and components were not changed."), FText::FromString(GetTypeName(Type)), FText::FromString(Actor->GetActorLabel()), FText::AsNumber(DifferenceCount));
	return Result;
}
