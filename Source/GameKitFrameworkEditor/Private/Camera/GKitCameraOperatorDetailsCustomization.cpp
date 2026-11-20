#include "Camera/GKitCameraOperatorDetailsCustomization.h"

#include "Camera/GKitCameraOperatorComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/GKitCameraTrackingComponent.h"
#include "Camera/GKitSpringArmComponent.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Kismet2/ComponentEditorUtils.h"
#include "PropertyHandle.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Textures/SlateIcon.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "GKitCameraOperatorDetailsCustomization"

namespace
{
	struct FComponentPickerOption
	{
		FName ReferenceName;
		FText DisplayName;
		FText ToolTip;
	};

	FText MakeFriendlyComponentLabel(const FName ComponentName)
	{
		FString Label = ComponentName.ToString();
		Label.RemoveFromEnd(TEXT("_GEN_VARIABLE"));
		return FText::FromString(Label);
	}

	TArray<FComponentPickerOption> GetAuthoredComponentOptions(
		const UGKitCameraOperatorComponent* Operator, const UClass* RequiredClass)
	{
		TArray<FComponentPickerOption> Result;
		TSet<FName> AddedNames;
		if (!IsValid(Operator) || !IsValid(RequiredClass)) return Result;

		UBlueprintGeneratedClass* GeneratedClass = nullptr;
		if (const AActor* Owner = Operator->GetOwner())
		{
			GeneratedClass = Cast<UBlueprintGeneratedClass>(Owner->GetClass());
		}
		if (!GeneratedClass)
		{
			GeneratedClass = Operator->GetTypedOuter<UBlueprintGeneratedClass>();
		}
		if (!GeneratedClass) return Result;

		auto AddOption = [&Result, &AddedNames, RequiredClass](const FName ReferenceName,
			const UActorComponent* Component, const FText& DisplayName)
		{
			if (ReferenceName.IsNone() || !IsValid(Component) || !Component->IsA(RequiredClass)
				|| AddedNames.Contains(ReferenceName)) return;

			AddedNames.Add(ReferenceName);
			FComponentPickerOption& Option = Result.AddDefaulted_GetRef();
			Option.ReferenceName = ReferenceName;
			Option.DisplayName = DisplayName;
			Option.ToolTip = Component->GetClass()->GetDisplayNameText();
		};

		// Use the SCS variable name used by Blueprint compilation. It resolves through
		// FComponentReference::ComponentProperty and avoids generated template object names.
		for (UClass* Class = GeneratedClass; Class; Class = Class->GetSuperClass())
		{
			UBlueprintGeneratedClass* BlueprintClass = Cast<UBlueprintGeneratedClass>(Class);
			if (!BlueprintClass || !BlueprintClass->SimpleConstructionScript) continue;

			for (USCS_Node* Node : BlueprintClass->SimpleConstructionScript->GetAllNodes())
			{
				if (!IsValid(Node)) continue;
				UActorComponent* Template = Node->GetActualComponentTemplate(GeneratedClass);
				if (!IsValid(Template)) Template = Node->ComponentTemplate.Get();
				AddOption(Node->GetVariableName(), Template, MakeFriendlyComponentLabel(Node->GetVariableName()));
			}
		}

		// Include native components too; their reflected property names are already the
		// stable ComponentProperty identifiers used by FComponentReference.
		if (AActor* CDO = GeneratedClass->GetDefaultObject<AActor>())
		{
			TArray<UActorComponent*> Components;
			CDO->GetComponents(Components);
			for (UActorComponent* Component : Components)
			{
				if (!IsValid(Component) || !Component->IsA(RequiredClass)) continue;
				const FName ReferenceName = FComponentEditorUtils::FindVariableNameGivenComponentInstance(Component);
				AddOption(ReferenceName, Component, MakeFriendlyComponentLabel(ReferenceName));
			}
		}

		return Result;
	}

	void AddComponentReferenceRow(IDetailCategoryBuilder& Category, IDetailLayoutBuilder& DetailBuilder,
		const TArray<TWeakObjectPtr<UGKitCameraOperatorComponent>>& Operators, const FName PropertyName,
		const UClass* RequiredClass)
	{
		TSharedRef<IPropertyHandle> PropertyHandle = DetailBuilder.GetProperty(
			PropertyName, UGKitCameraOperatorComponent::StaticClass());
		DetailBuilder.HideProperty(PropertyHandle);

		TSharedPtr<IPropertyHandle> ComponentNameHandle = PropertyHandle->GetChildHandle(
			GET_MEMBER_NAME_CHECKED(FBaseComponentReference, ComponentProperty));
		TSharedPtr<IPropertyHandle> PathHandle = PropertyHandle->GetChildHandle(
			GET_MEMBER_NAME_CHECKED(FBaseComponentReference, PathToComponent));
		TSharedPtr<IPropertyHandle> OtherActorHandle = PropertyHandle->GetChildHandle(
			GET_MEMBER_NAME_CHECKED(FComponentReference, OtherActor));
		if (!ComponentNameHandle.IsValid() || !PathHandle.IsValid() || !OtherActorHandle.IsValid()) return;

		TArray<FComponentPickerOption> Options;
		if (Operators.Num() == 1 && Operators[0].IsValid())
		{
			Options = GetAuthoredComponentOptions(Operators[0].Get(), RequiredClass);
		}

		Category.AddCustomRow(PropertyHandle->GetPropertyDisplayName())
		.NameContent()
		[
			PropertyHandle->CreatePropertyNameWidget()
		]
		.ValueContent()
		.MinDesiredWidth(180.0f)
		[
			SNew(SComboButton)
			.ToolTipText(PropertyHandle->GetToolTipText())
			.ButtonContent()
			[
				SNew(STextBlock)
				.Text_Lambda([ComponentNameHandle, Operators]()
				{
					if (Operators.Num() != 1 || !Operators[0].IsValid())
					{
						return LOCTEXT("SelectOneOperator", "Select one Camera Operator");
					}
					FName SelectedName = NAME_None;
					ComponentNameHandle->GetValue(SelectedName);
					return SelectedName.IsNone()
						? LOCTEXT("NoComponentSelected", "None")
						: MakeFriendlyComponentLabel(SelectedName);
				})
				.Font(IDetailLayoutBuilder::GetDetailFont())
			]
			.OnGetMenuContent_Lambda([Options, Operators, ComponentNameHandle, PathHandle, OtherActorHandle]() -> TSharedRef<SWidget>
			{
				FMenuBuilder MenuBuilder(true, nullptr);
				if (Operators.Num() != 1 || !Operators[0].IsValid())
				{
					MenuBuilder.AddMenuEntry(LOCTEXT("SelectOneOperatorMenu", "Select one Camera Operator at a time"),
						FText::GetEmpty(), FSlateIcon(), FUIAction());
					return MenuBuilder.MakeWidget();
				}

				MenuBuilder.AddMenuEntry(LOCTEXT("ClearComponentReference", "None"), FText::GetEmpty(), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([ComponentNameHandle, PathHandle, OtherActorHandle]()
					{
						ComponentNameHandle->SetValue(NAME_None);
						PathHandle->SetValue(FString());
						OtherActorHandle->SetValue(static_cast<UObject*>(nullptr));
					})));

				for (const FComponentPickerOption& Option : Options)
				{
					MenuBuilder.AddMenuEntry(Option.DisplayName, Option.ToolTip, FSlateIcon(),
						FUIAction(FExecuteAction::CreateLambda([Option, ComponentNameHandle, PathHandle, OtherActorHandle]()
						{
							ComponentNameHandle->SetValue(Option.ReferenceName);
							PathHandle->SetValue(FString());
							OtherActorHandle->SetValue(static_cast<UObject*>(nullptr));
						})));
				}
				return MenuBuilder.MakeWidget();
			})
		];
	}
}

TSharedRef<IDetailCustomization> FGKitCameraOperatorDetailsCustomization::MakeInstance()
{
	return MakeShared<FGKitCameraOperatorDetailsCustomization>();
}

void FGKitCameraOperatorDetailsCustomization::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	TArray<TWeakObjectPtr<UObject>> ObjectsBeingCustomized;
	DetailBuilder.GetObjectsBeingCustomized(ObjectsBeingCustomized);
	TArray<TWeakObjectPtr<UGKitCameraOperatorComponent>> Operators;
	for (const TWeakObjectPtr<UObject>& Object : ObjectsBeingCustomized)
	{
		if (UGKitCameraOperatorComponent* Operator = Cast<UGKitCameraOperatorComponent>(Object.Get()))
		{
			Operators.Add(Operator);
		}
	}
	if (Operators.IsEmpty()) return;

	IDetailCategoryBuilder& ComponentsCategory = DetailBuilder.EditCategory(
		TEXT("GKit Camera|Components"), LOCTEXT("ComponentsCategory", "Components"));
	AddComponentReferenceRow(ComponentsCategory, DetailBuilder, Operators,
		GET_MEMBER_NAME_CHECKED(UGKitCameraOperatorComponent, CameraAnchorComponentReference), UGKitCameraTrackingComponent::StaticClass());
	AddComponentReferenceRow(ComponentsCategory, DetailBuilder, Operators,
		GET_MEMBER_NAME_CHECKED(UGKitCameraOperatorComponent, AimTargetComponentReference), UGKitCameraTrackingComponent::StaticClass());
	AddComponentReferenceRow(ComponentsCategory, DetailBuilder, Operators,
		GET_MEMBER_NAME_CHECKED(UGKitCameraOperatorComponent, SpringArmComponentReference), UGKitSpringArmComponent::StaticClass());
	AddComponentReferenceRow(ComponentsCategory, DetailBuilder, Operators,
		GET_MEMBER_NAME_CHECKED(UGKitCameraOperatorComponent, CameraComponentReference), UCameraComponent::StaticClass());

	IDetailCategoryBuilder& CameraCategory = DetailBuilder.EditCategory(
		TEXT("GKit Camera"), LOCTEXT("GKitCameraCategory", "GKit Camera"));
	CameraCategory.AddCustomRow(LOCTEXT("RefreshRigDefaultsSearch", "Refresh Rig Defaults"))
	.NameContent()
	[
		SNew(STextBlock)
		.Text(LOCTEXT("RefreshRigDefaultsLabel", "Rig Defaults"))
		.Font(IDetailLayoutBuilder::GetDetailFont())
	]
	.ValueContent()
	.MinDesiredWidth(160.0f)
	[
		SNew(SButton)
		.Text(LOCTEXT("RefreshRigDefaultsButton", "Refresh from Components"))
		.ToolTipText(LOCTEXT("RefreshRigDefaultsTooltip", "Re-capture the authored Anchor, Aim Target, SpringArm and Camera values as this rig's baseline."))
		.OnClicked_Lambda([Operators]()
		{
			for (const TWeakObjectPtr<UGKitCameraOperatorComponent>& Operator : Operators)
			{
				if (Operator.IsValid()) Operator->RefreshRigDefaults();
			}
			return FReply::Handled();
		})
	];
}

#undef LOCTEXT_NAMESPACE
