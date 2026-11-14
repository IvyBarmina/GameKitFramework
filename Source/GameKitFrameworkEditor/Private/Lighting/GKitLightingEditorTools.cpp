#include "Lighting/GKitLightingEditorTools.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Editor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/Selection.h"
#include "Engine/TextureCube.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Editor/EditorEngine.h"
#include "Environment/Lighting/GKitLightingPreset.h"
#include "ScopedTransaction.h"

namespace
{
	constexpr TCHAR DefaultPresetPath[] = TEXT("/GameKitFramework/Environment/Lighting/DA_GKitLighting_Default.DA_GKitLighting_Default");
	constexpr float ScalarTolerance = 0.01f;
	constexpr float ColorTolerance = 0.001f;

	struct FLightingSetting
	{
		FGKitLightingPropertyValue Value;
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
			if (const UEnum* Enum = StaticEnum<T>())
			{
				return Enum->GetDisplayNameTextByValue(static_cast<int64>(Value)).ToString();
			}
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
		if (const UEnum* Enum = StaticEnum<TEnum>())
		{
			return Enum->GetDisplayNameTextByValue(static_cast<int64>(Value.GetValue())).ToString();
		}
		return FString::FromInt(static_cast<int32>(Value.GetValue()));
	}

	FString FormatValue(const bool Value)
	{
		return Value ? TEXT("True") : TEXT("False");
	}

	FString FormatNumber(const double Value)
	{
		FString Formatted = FString::Printf(TEXT("%.3f"), Value);
		while (Formatted.Contains(TEXT(".")) && Formatted.EndsWith(TEXT("0")))
		{
			Formatted.LeftChopInline(1, EAllowShrinking::No);
		}
		if (Formatted.EndsWith(TEXT(".")))
		{
			Formatted.LeftChopInline(1, EAllowShrinking::No);
		}
		return Formatted;
	}

	FString FormatValue(const float Value)
	{
		return FormatNumber(Value);
	}

	FString FormatValue(const double Value)
	{
		return FormatNumber(Value);
	}

	FString FormatValue(const FVector& Value)
	{
		return FString::Printf(TEXT("(X=%s, Y=%s, Z=%s)"), *FormatNumber(Value.X), *FormatNumber(Value.Y), *FormatNumber(Value.Z));
	}

	FString FormatValue(const FRotator& Value)
	{
		return FString::Printf(TEXT("(Pitch=%s, Yaw=%s, Roll=%s)"), *FormatNumber(Value.Pitch), *FormatNumber(Value.Yaw), *FormatNumber(Value.Roll));
	}

	FString FormatValue(const FLinearColor& Value)
	{
		return FString::Printf(TEXT("(R=%s, G=%s, B=%s, A=%s)"), *FormatNumber(Value.R), *FormatNumber(Value.G), *FormatNumber(Value.B), *FormatNumber(Value.A));
	}

	FString FormatValue(const FVector4& Value)
	{
		return FString::Printf(TEXT("(X=%s, Y=%s, Z=%s, W=%s)"), *FormatNumber(Value.X), *FormatNumber(Value.Y), *FormatNumber(Value.Z), *FormatNumber(Value.W));
	}

	FString FormatValue(const FColor& Value)
	{
		return Value.ToString();
	}

	template<typename TObject>
	FString FormatObject(const TObject* Object)
	{
		return Object ? Object->GetName() : TEXT("None");
	}

	template<typename TValue, typename TSetter>
	void AddSetting(TArray<FLightingSetting>& OutSettings, const TCHAR* Name, const TValue& Current, const TValue& Expected, TSetter&& Setter)
	{
		FLightingSetting& Setting = OutSettings.AddDefaulted_GetRef();
		Setting.Value.Property = Name;
		Setting.Value.Current = FormatValue(Current);
		Setting.Value.Expected = FormatValue(Expected);
		Setting.Value.bMatches = ValuesMatch(Current, Expected);
		Setting.Apply = [Expected, Setter = Forward<TSetter>(Setter)]() mutable
		{
			Setter(Expected);
		};
	}

	template<typename TObject, typename TSetter>
	void AddObjectSetting(TArray<FLightingSetting>& OutSettings, const TCHAR* Name, TObject* Current, TObject* Expected, TSetter&& Setter)
	{
		FLightingSetting& Setting = OutSettings.AddDefaulted_GetRef();
		Setting.Value.Property = Name;
		Setting.Value.Current = FormatObject(Current);
		Setting.Value.Expected = FormatObject(Expected);
		Setting.Value.CurrentTooltip = Current ? Current->GetPathName() : TEXT("None");
		Setting.Value.ExpectedTooltip = Expected ? Expected->GetPathName() : TEXT("None");
		Setting.Value.bMatches = Current == Expected;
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
			Count += Setting.Value.bMatches ? 0 : 1;
		}
		return Count;
	}

	UGKitLightingPreset* LoadDefaultPreset()
	{
		return LoadObject<UGKitLightingPreset>(nullptr, DefaultPresetPath);
	}

	UWorld* GetReadyEditorWorld()
	{
		if (!GEditor)
		{
			return nullptr;
		}

		UWorld* EditorWorld = GEditor->GetEditorWorldContext().World();
		if (!IsValid(EditorWorld)
			|| EditorWorld->WorldType != EWorldType::Editor
			|| !EditorWorld->PersistentLevel
			|| EditorWorld->bIsTearingDown
			|| EditorWorld->IsBeingCleanedUp()
			|| EditorWorld->IsCleanedUp())
		{
			return nullptr;
		}

		return EditorWorld;
	}

	TArray<AActor*> GetSelectedActors()
	{
		TArray<AActor*> OutActors;
		if (!GEditor)
		{
			return OutActors;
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
		return OutActors;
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

	FString GetExpectedActorLabel(const EGKitLightingType Type)
	{
		switch (Type)
		{
		case EGKitLightingType::DirectionalLight: return TEXT("GKit_DirectionalLight");
		case EGKitLightingType::SkyLight: return TEXT("GKit_SkyLight");
		case EGKitLightingType::SkyAtmosphere: return TEXT("GKit_SkyAtmosphere");
		case EGKitLightingType::HeightFog: return TEXT("GKit_HeightFog");
		case EGKitLightingType::PostProcess: return TEXT("GKit_PostProcess");
		default: return TEXT("GKit_Lighting");
		}
	}

	FName GetActorTag(const EGKitLightingType Type)
	{
		switch (Type)
		{
		case EGKitLightingType::DirectionalLight: return FName(TEXT("GKit.Lighting.DirectionalLight"));
		case EGKitLightingType::SkyLight: return FName(TEXT("GKit.Lighting.SkyLight"));
		case EGKitLightingType::SkyAtmosphere: return FName(TEXT("GKit.Lighting.SkyAtmosphere"));
		case EGKitLightingType::HeightFog: return FName(TEXT("GKit.Lighting.HeightFog"));
		case EGKitLightingType::PostProcess: return FName(TEXT("GKit.Lighting.PostProcess"));
		default: return NAME_None;
		}
	}

	TArray<AActor*> GetGKitLightingCandidates(const EGKitLightingType Type)
	{
		TArray<AActor*> Candidates;
		UWorld* EditorWorld = GetReadyEditorWorld();
		if (!EditorWorld)
		{
			return Candidates;
		}

		const FName ExpectedTag = GetActorTag(Type);
		const FString ExpectedLabel = GetExpectedActorLabel(Type);
		for (TActorIterator<AActor> It(EditorWorld); It; ++It)
		{
			AActor* Actor = *It;
			if (!IsValid(Actor) || !FindTarget(Actor, Type))
			{
				continue;
			}

			const bool bHasGKitTag = Actor->Tags.Contains(ExpectedTag);
			const bool bMatchesLegacyFallback = Actor->GetFolderPath() == FName(TEXT("Lighting"))
				&& Actor->GetActorLabel().Equals(ExpectedLabel, ESearchCase::CaseSensitive);
			if (bHasGKitTag || bMatchesLegacyFallback)
			{
				Candidates.Add(Actor);
			}
		}
		return Candidates;
	}

	UClass* GetActorClass(const EGKitLightingType Type)
	{
		switch (Type)
		{
		case EGKitLightingType::DirectionalLight: return ADirectionalLight::StaticClass();
		case EGKitLightingType::SkyLight: return ASkyLight::StaticClass();
		case EGKitLightingType::SkyAtmosphere: return ASkyAtmosphere::StaticClass();
		case EGKitLightingType::HeightFog: return AExponentialHeightFog::StaticClass();
		case EGKitLightingType::PostProcess: return APostProcessVolume::StaticClass();
		default: return nullptr;
		}
	}

	FVector GetInitialLocation(const EGKitLightingType Type)
	{
		switch (Type)
		{
		case EGKitLightingType::DirectionalLight: return FVector(0.0, 0.0, 0.0);
		case EGKitLightingType::SkyLight: return FVector(0.0, 0.0, 100.0);
		case EGKitLightingType::SkyAtmosphere: return FVector(0.0, 0.0, 200.0);
		case EGKitLightingType::HeightFog: return FVector(0.0, 0.0, 300.0);
		case EGKitLightingType::PostProcess: return FVector(0.0, 0.0, 400.0);
		default: return FVector::ZeroVector;
		}
	}

	void AddDirectionalSettings(TArray<FLightingSetting>& Settings, UDirectionalLightComponent* Light, const UGKitLightingPreset& Preset)
	{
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
		Result.Type = Type;
		Result.TargetActorLabel = Actor->GetActorLabel();
		Result.bSucceeded = true;
		Result.DifferenceCount = GetDifferences(Settings);
		Result.MatchCount = Settings.Num() - Result.DifferenceCount;
		Result.Properties.Reserve(Settings.Num());
		for (const FLightingSetting& Setting : Settings)
		{
			Result.Properties.Add(Setting.Value);
		}
		Result.Message = FText::Format(
			NSLOCTEXT("GKitLightingTools", "LightingCheckSummary", "Checked {0}: {1} matching, {2} different."),
			FText::FromString(Actor->GetActorLabel()), FText::AsNumber(Result.MatchCount), FText::AsNumber(Result.DifferenceCount));
		return Result;
	}
}

FGKitLightingActorStatus FGKitLightingEditorTools::GetActorStatus(const EGKitLightingType Type)
{
	FGKitLightingActorStatus Status;
	for (AActor* Actor : GetGKitLightingCandidates(Type))
	{
		Status.Candidates.Add(Actor);
	}

	TArray<AActor*> SelectedActors;
	for (AActor* Actor : GetSelectedActors())
	{
		if (FindTarget(Actor, Type))
		{
			SelectedActors.Add(Actor);
		}
	}

	if (SelectedActors.Num() == 1)
	{
		Status.TargetActor = SelectedActors[0];
		Status.bTargetFromSelection = true;
	}
	else if (SelectedActors.Num() > 1)
	{
		Status.bAmbiguous = true;
	}
	else if (Status.Candidates.Num() == 1)
	{
		Status.TargetActor = Status.Candidates[0];
	}
	else if (Status.Candidates.Num() > 1)
	{
		Status.bAmbiguous = true;
	}

	AActor* TargetActor = Status.TargetActor.Get();
	if (Status.Candidates.Num() > 1)
	{
		Status.StatusText = FText::Format(NSLOCTEXT("GKitLightingTools", "MultipleFound", "Multiple Found ({0})"), FText::AsNumber(Status.Candidates.Num()));
	}
	else if (SelectedActors.Num() > 1)
	{
		Status.StatusText = FText::Format(NSLOCTEXT("GKitLightingTools", "MultipleSelected", "Multiple Selected ({0})"), FText::AsNumber(SelectedActors.Num()));
	}
	else if (TargetActor)
	{
		Status.StatusText = Status.bTargetFromSelection && Status.Candidates.IsEmpty()
			? NSLOCTEXT("GKitLightingTools", "SelectedCompatibleActor", "Found · selected Actor")
			: NSLOCTEXT("GKitLightingTools", "Found", "Found");
		Status.TargetLabel = FText::FromString(TargetActor->GetActorLabel());
	}
	else
	{
		Status.StatusText = NSLOCTEXT("GKitLightingTools", "NotFound", "Not Found");
	}

	if (Status.Candidates.Num() > 1 && TargetActor)
	{
		Status.TargetLabel = FText::Format(NSLOCTEXT("GKitLightingTools", "SelectedFromMultiple", "Selected: {0}"), FText::FromString(TargetActor->GetActorLabel()));
	}

	Status.bCanCreate = Status.Candidates.IsEmpty() && !TargetActor && !Status.bAmbiguous;
	return Status;
}

bool FGKitLightingEditorTools::CanCheck(const EGKitLightingType Type)
{
	const FGKitLightingActorStatus Status = GetActorStatus(Type);
	return !Status.bAmbiguous && Status.TargetActor.IsValid();
}

bool FGKitLightingEditorTools::CanSetup(const EGKitLightingType Type)
{
	return CanCheck(Type);
}

bool FGKitLightingEditorTools::CanSelect(const EGKitLightingType Type)
{
	const FGKitLightingActorStatus Status = GetActorStatus(Type);
	return Status.TargetActor.IsValid() || !Status.Candidates.IsEmpty();
}

bool FGKitLightingEditorTools::CanCreate(const EGKitLightingType Type)
{
	return GetActorStatus(Type).bCanCreate;
}

FGKitLightingOperationResult FGKitLightingEditorTools::CheckSelected(const EGKitLightingType Type)
{
	FGKitLightingOperationResult Result;
	Result.Type = Type;
	const FGKitLightingActorStatus Status = GetActorStatus(Type);
	AActor* Actor = Status.TargetActor.Get();
	if (!Actor || Status.bAmbiguous)
	{
		Result.Message = Status.StatusText;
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
	Result.Type = Type;
	const FGKitLightingActorStatus Status = GetActorStatus(Type);
	AActor* Actor = Status.TargetActor.Get();
	if (!Actor || Status.bAmbiguous)
	{
		Result.Message = Status.StatusText;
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
		Result.TargetActorLabel = Actor->GetActorLabel();
		Result.MatchCount = Settings.Num();
		Result.Message = FText::Format(NSLOCTEXT("GKitLightingTools", "AlreadyConfigured", "{0}: No Changes Needed."), FText::FromString(Actor->GetActorLabel()));
		return Result;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("GKitLightingTools", "SetupLightingSettingsTransaction", "Setup GKit Lighting Settings"));
	Actor->Modify();
	Target->Modify();
	for (FLightingSetting& Setting : Settings)
	{
		if (!Setting.Value.bMatches)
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
	Result.TargetActorLabel = Actor->GetActorLabel();
	Result.DifferenceCount = DifferenceCount;
	Result.MatchCount = Settings.Num() - DifferenceCount;
	Result.Message = FText::Format(NSLOCTEXT("GKitLightingTools", "SetupComplete", "{0}: updated {1} properties."), FText::FromString(Actor->GetActorLabel()), FText::AsNumber(DifferenceCount));
	return Result;
}

FGKitLightingOperationResult FGKitLightingEditorTools::CreateActor(const EGKitLightingType Type)
{
	FGKitLightingOperationResult Result;
	Result.Type = Type;
	const FGKitLightingActorStatus Status = GetActorStatus(Type);
	if (!Status.bCanCreate)
	{
		Result.Message = Status.StatusText.IsEmpty()
			? NSLOCTEXT("GKitLightingTools", "CreateAlreadyExists", "A matching lighting Actor already exists. Select it or resolve the multiple matches before creating another.")
			: Status.StatusText;
		return Result;
	}

	UGKitLightingPreset* Preset = LoadDefaultPreset();
	if (!Preset)
	{
		Result.Message = NSLOCTEXT("GKitLightingTools", "MissingPresetCreate", "DA_GKitLighting_Default could not be loaded; no Actor was created.");
		return Result;
	}

	if (!GEditor)
	{
		Result.Message = NSLOCTEXT("GKitLightingTools", "NoEditorCreate", "Unreal Editor is unavailable; no Actor was created.");
		return Result;
	}

	UWorld* EditorWorld = GEditor->GetEditorWorldContext().World();
	ULevel* CurrentLevel = EditorWorld ? EditorWorld->GetCurrentLevel() : nullptr;
	UClass* ActorClass = GetActorClass(Type);
	if (!EditorWorld || !CurrentLevel || !ActorClass)
	{
		Result.Message = NSLOCTEXT("GKitLightingTools", "NoEditorWorldCreate", "An editable current level is required; no Actor was created.");
		return Result;
	}

	const FVector Location = GetInitialLocation(Type);
	const FRotator Rotation = FRotator::ZeroRotator;
	FScopedTransaction Transaction(FText::Format(
		NSLOCTEXT("GKitLightingTools", "CreateLightingActorTransaction", "Create GKit {0}"),
		FText::FromString(GetTypeName(Type))));
	CurrentLevel->Modify();
	CurrentLevel->MarkPackageDirty();

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.OverrideLevel = CurrentLevel;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParameters.ObjectFlags |= RF_Transactional;
	AActor* Actor = EditorWorld->SpawnActor(ActorClass, &Location, &Rotation, SpawnParameters);
	if (!Actor)
	{
		Transaction.Cancel();
		Result.Message = NSLOCTEXT("GKitLightingTools", "SpawnLightingActorFailed", "Unreal could not create the lighting Actor.");
		return Result;
	}

	Actor->Modify();
	Actor->SetActorLabel(GetExpectedActorLabel(Type));
	Actor->SetFolderPath(FName(TEXT("Lighting")));
	Actor->Tags.AddUnique(GetActorTag(Type));

	UObject* Target = nullptr;
	TArray<FLightingSetting> Settings;
	if (!BuildSettings(Actor, Type, *Preset, Target, Settings))
	{
		EditorWorld->DestroyActor(Actor);
		Result.Message = NSLOCTEXT("GKitLightingTools", "CreatedActorNoComponent", "The Actor was created without the expected lighting component and was removed.");
		return Result;
	}

	Target->Modify();
	for (FLightingSetting& Setting : Settings)
	{
		if (!Setting.Value.bMatches)
		{
			Setting.Apply();
			++Result.DifferenceCount;
		}
	}
	Target->PostEditChange();
	Actor->PostEditMove(true);
	Actor->MarkPackageDirty();
	CurrentLevel->MarkPackageDirty();
	ULevel::LevelDirtiedEvent.Broadcast();

	if (GEditor)
	{
		GEditor->SelectNone(false, true);
		GEditor->SelectActor(Actor, true, true, true);
		GEditor->MoveViewportCamerasToActor(*Actor, true);
		GEditor->RedrawLevelEditingViewports();
	}

	Result.bSucceeded = true;
	Result.bChanged = true;
	Result.TargetActorLabel = Actor->GetActorLabel();
	Result.Message = FText::Format(
		NSLOCTEXT("GKitLightingTools", "CreateLightingActorSuccess", "Created {0} with the default preset."),
		FText::FromString(Actor->GetActorLabel()));
	return Result;
}

bool FGKitLightingEditorTools::SelectActor(const EGKitLightingType Type, AActor* SpecificActor)
{
	if (!GEditor)
	{
		return false;
	}

	const FGKitLightingActorStatus Status = GetActorStatus(Type);
	AActor* Actor = SpecificActor;
	if (!Actor)
	{
		Actor = Status.TargetActor.Get();
	}
	if (!IsValid(Actor) || !FindTarget(Actor, Type))
	{
		return false;
	}

	GEditor->SelectNone(false, true);
	GEditor->SelectActor(Actor, true, true, true);
	GEditor->MoveViewportCamerasToActor(*Actor, true);
	GEditor->RedrawLevelEditingViewports();
	return true;
}
