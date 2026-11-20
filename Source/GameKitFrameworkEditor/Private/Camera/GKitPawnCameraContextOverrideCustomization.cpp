#include "Camera/GKitPawnCameraContextOverrideCustomization.h"

#include "Camera/GKitCameraContextDefinition.h"
#include "Camera/GKitCameraSyncComponent.h"
#include "DetailWidgetRow.h"
#include "GameFramework/Actor.h"
#include "PropertyHandle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "GKitPawnCameraContextOverrideCustomization"

TSharedRef<IPropertyTypeCustomization> FGKitPawnCameraContextOverrideCustomization::MakeInstance()
{
	return MakeShared<FGKitPawnCameraContextOverrideCustomization>();
}

void FGKitPawnCameraContextOverrideCustomization::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle,
	FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils&)
{
	ContextHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FGKitPawnCameraContextOverride, Context));
	RigClassHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FGKitPawnCameraContextOverride, RigClassOverride));
	ModeHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FGKitPawnCameraContextOverride, InitialModeOverride));

	HeaderRow.NameContent()
	[
		SNew(STextBlock)
		.Text(LOCTEXT("ContextOverrideLabel", "Camera Context Override"))
		.Font(IPropertyTypeCustomizationUtils::GetRegularFont())
	]
	.ValueContent()
	.MinDesiredWidth(600.0f)
	.MaxDesiredWidth(1000.0f)
	[
		SNew(SUniformGridPanel)
		.SlotPadding(FMargin(3.0f, 0.0f))
		+ SUniformGridPanel::Slot(0, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(LOCTEXT("ContextLabel", "Context"))
				.Font(IPropertyTypeCustomizationUtils::GetRegularFont())
			]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			[
				ContextHandle.IsValid() ? ContextHandle->CreatePropertyValueWidget() : SNullWidget::NullWidget
			]
		]
		+ SUniformGridPanel::Slot(1, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(LOCTEXT("RigClassLabel", "Override Rig Class"))
				.Font(IPropertyTypeCustomizationUtils::GetRegularFont())
			]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			[
				RigClassHandle.IsValid() ? RigClassHandle->CreatePropertyValueWidget() : SNullWidget::NullWidget
			]
		]
		+ SUniformGridPanel::Slot(2, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(LOCTEXT("ModeLabel", "Override Initial Mode"))
				.Font(IPropertyTypeCustomizationUtils::GetRegularFont())
			]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			[
				SAssignNew(ModeComboBox, SComboBox<FModeOption>)
				.OptionsSource(&ModeOptions)
				.OnGenerateWidget(this, &FGKitPawnCameraContextOverrideCustomization::GenerateModeWidget)
				.OnSelectionChanged(this, &FGKitPawnCameraContextOverrideCustomization::HandleModeSelected)
				[
					SNew(STextBlock)
					.Text_Lambda([this]()
					{
						const FName SelectedMode = GetSelectedMode();
						return SelectedMode.IsNone()
							? LOCTEXT("ContextDefaultMode", "Context Default")
							: FText::FromName(SelectedMode);
					})
				]
			]
		]
	];

	if (ContextHandle.IsValid())
	{
		ContextHandle->SetOnPropertyValueChanged(FSimpleDelegate::CreateSP(this,
			&FGKitPawnCameraContextOverrideCustomization::RefreshModeOptions));
	}
	if (RigClassHandle.IsValid())
	{
		RigClassHandle->SetOnPropertyValueChanged(FSimpleDelegate::CreateSP(this,
			&FGKitPawnCameraContextOverrideCustomization::RefreshModeOptions));
	}
	RefreshModeOptions();
}

void FGKitPawnCameraContextOverrideCustomization::CustomizeChildren(TSharedRef<IPropertyHandle>,
	IDetailChildrenBuilder&, IPropertyTypeCustomizationUtils&)
{
}

void FGKitPawnCameraContextOverrideCustomization::RefreshModeOptions()
{
	ModeOptions.Reset();
	for (const FName Mode : UGKitCameraContextDefinition::GetAvailableModesForRigClass(GetSelectedRigClass()))
	{
		ModeOptions.Add(MakeShared<FName>(Mode));
	}
	if (ModeComboBox.IsValid())
	{
		ModeComboBox->RefreshOptions();
		const FName CurrentMode = GetSelectedMode();
		for (const FModeOption& Option : ModeOptions)
		{
			if (Option.IsValid() && *Option == CurrentMode)
			{
				ModeComboBox->SetSelectedItem(Option);
				return;
			}
		}
		ModeComboBox->ClearSelection();
	}
}

FName FGKitPawnCameraContextOverrideCustomization::GetSelectedMode() const
{
	FName Mode = NAME_None;
	if (ModeHandle.IsValid()) ModeHandle->GetValue(Mode);
	return Mode;
}

TSubclassOf<AActor> FGKitPawnCameraContextOverrideCustomization::GetSelectedRigClass() const
{
	UObject* ClassObject = nullptr;
	if (RigClassHandle.IsValid() && RigClassHandle->GetValue(ClassObject) == FPropertyAccess::Success)
	{
		if (UClass* RigClass = Cast<UClass>(ClassObject); RigClass && RigClass->IsChildOf(AActor::StaticClass())) return RigClass;
	}

	UObject* ContextObject = nullptr;
	if (ContextHandle.IsValid() && ContextHandle->GetValue(ContextObject) == FPropertyAccess::Success)
	{
		if (const UGKitCameraContextDefinition* Context = Cast<UGKitCameraContextDefinition>(ContextObject))
		{
			const bool bContextCreatesRig = Context->RigInitialization == EGKitCameraRigInitialization::AlwaysCreateNew
				|| (Context->RigInitialization == EGKitCameraRigInitialization::UseExplicitElseFallback
					&& Context->Fallback == EGKitCameraFallbackPolicy::CreateNewRig);
			if (!bContextCreatesRig) return nullptr;
			return Context->DefaultRigClass;
		}
	}
	return nullptr;
}

TSharedRef<SWidget> FGKitPawnCameraContextOverrideCustomization::GenerateModeWidget(FModeOption Option) const
{
	const FText Label = Option.IsValid() && !Option->IsNone()
		? FText::FromName(*Option)
		: LOCTEXT("UseContextDefault", "Use Context Default");
	return SNew(STextBlock).Text(Label).Font(IPropertyTypeCustomizationUtils::GetRegularFont());
}

void FGKitPawnCameraContextOverrideCustomization::HandleModeSelected(FModeOption Option, ESelectInfo::Type SelectInfo)
{
	if (!Option.IsValid() || SelectInfo == ESelectInfo::Direct || !ModeHandle.IsValid()) return;
	ModeHandle->SetValue(*Option);
}

#undef LOCTEXT_NAMESPACE
